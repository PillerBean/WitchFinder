// WitchFinder v0.3 core regression tests (no Qt).
//
// v0.3 changes the search model from explicit region rectangles to a
// centre/radius square per platform (derived region bounds), adds selectable
// Java/Bedrock version groups, Bedrock structure/biome generation through the
// isolated WitchFinderBedrock DLL, a Bedrock spawn-shell coverage solver and
// an early-stop variant of the Java terrain estimate.
//
// Covers:
//   * seed parsing, SearchConfig defaults / validation / centre-radius clipping
//   * version registry (6 Java groups, 17 Bedrock groups, labels + mappings)
//   * Java version groups: structure position, swamp gate, estimates
//   * known 11-point low-Y regression + early-stop equivalence for hits
//   * centre/radius inclusion/exclusion at exact boundaries
//   * search: hit set, progress, sorting, thread-count independence
//   * Bedrock structure/gate vectors, version differences, small-square totals
//   * Bedrock spawn model rules (legacy / D=4 / D>4) and coverage solver
//   * Bedrock runSearch pipeline + cancellation + thread consistency
//   * cancellation, SearchJob state machine, invalid configuration errors
//   * biome palette and biome-grid sampling basics
//   * Java native exact tier / Y range / maxResults / two search modes:
//     supported-version mapping, 11 reference exact Ys, default-range exact
//     hit, 26.4 fallback, pre-set/mid-run cancellation, thread determinism
//
// The optional `--benchmark` mode is used by benchmarks/benchmark.ps1.
#include "app/search_job.h"
#include "app/log_bus.h"
#include "core/model/types.h"
#include "core/search/bedrock_coverage.h"
#include "core/search/bedrock_mechanics.h"
#include "core/search/search_engine.h"
#include "core/gpu/java263_opencl.h"
#include "core/worldgen/bedrock_adapter.h"
#include "core/worldgen/biome_map.h"
#include "core/worldgen/biome_palette.h"
#include "core/worldgen/cubiomes_adapter.h"
extern "C" {
#include "core/worldgen/java263/density263.h"
#include "core/worldgen/java263/gate263.h"
#include "core/worldgen/java263/height263.h"
#include "core/worldgen/java263/java263_zoom.h"
#include "core/worldgen/java263/noise263.h"
#include "core/worldgen/java263/rng.h"
#include "core/worldgen/java263/spline.h"
#include "core/worldgen/java263/biome_lookup_18.h"
#include "core/worldgen/java263/biome_lookup_192.h"
#include "core/worldgen/java263/biome_lookup_194.h"
#include "core/worldgen/java263/biome_lookup_120.h"
}
#include "core/worldgen/java263/java263_predictor.h"
#include "core/worldgen/version_registry.h"
#include "core/worldgen/world_gen_adapter.h"
#include "cubiomes_port/biomes.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using namespace witchfinder;

namespace {

int g_checks = 0;
int g_failures = 0;

void expect(bool condition, const char* expression, const char* file, int line) {
    ++g_checks;
    if (!condition) {
        std::fprintf(stderr, "FAIL %s:%d: %s\n", file, line, expression);
        ++g_failures;
    }
}

void expectEq(long long actual, long long expected, const char* expression, const char* file,
              int line) {
    ++g_checks;
    if (actual != expected) {
        std::fprintf(stderr, "FAIL %s:%d: %s -> actual %lld, expected %lld\n", file, line,
                     expression, actual, expected);
        ++g_failures;
    }
}

#define EXPECT(cond) expect((cond), #cond, __FILE__, __LINE__)
#define EXPECT_EQ(actual, expected)                                                           \
    expectEq(static_cast<long long>(actual), static_cast<long long>(expected),                 \
             #actual " == " #expected, __FILE__, __LINE__)

int floorDiv(int value, int divisor) {
    int q = value / divisor;
    int r = value % divisor;
    if (r != 0 && ((r < 0) != (divisor < 0))) --q;
    return q;
}

struct Known {
    int x;
    int z;
    int trueY;
    int approxY;  // measured v0.1/v0.2/v0.3 cubiomes-port estimate
};

// Public 11-point low-Y reference table (M33Galaxy/LowYSwampHut README §4.2).
const Known kKnown[] = {
    {-18740992, -18206128, -54, -55}, {15008, -2784, -54, -55},
    {7652592, -26905808, -43, -43},   {-12547840, 13669712, -43, -43},
    {8248000, 17264960, -44, -44},    {12008512, -681920, -47, -47},
    {-27133216, 20324032, -46, -46},  {29190240, -12559360, -53, -53},
    {14535024, -18059072, -47, -47},  {-13654720, -21911344, -53, -53},
    {-18756416, 6244480, -43, -52},
};

constexpr std::int64_t kKnownSeed = -143551518615525778LL;
constexpr int kJavaDefaultId = 6;      // 26.4 (current default; 26.3 is id 0)
constexpr int kBedrockModernId = 104;  // 1.21.60–26.10
// 1.16–1.17.41 uses the modern spawn model but still has the older biome gate
// at the known vector; 1.14 (id 110) and older are the legacy-spawn groups.
constexpr int kBedrockGateFalseFirstId = 109;
constexpr int kBedrockLegacyId = 110;

struct ProgressLog {
    std::mutex mutex;
    std::vector<SearchProgress> events;
    std::atomic<int> inCallback{0};
    std::atomic<bool> overlapped{false};

    void add(const SearchProgress& p) {
        if (inCallback.fetch_add(1, std::memory_order_acq_rel) != 0) {
            overlapped.store(true, std::memory_order_relaxed);
        }
        {
            std::lock_guard<std::mutex> lock(mutex);
            events.push_back(p);
        }
        inCallback.fetch_sub(1, std::memory_order_acq_rel);
    }

    std::vector<SearchProgress> snapshot() {
        std::lock_guard<std::mutex> lock(mutex);
        return events;
    }
};

double elapsedSince(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

void printOutcome(const char* label, const SearchOutcome& outcome) {
    std::printf("  %s: hits=%zu processed=%lld/%lld completed=%d cancelled=%d cov.valid=%d cov.count=%d totalHuts=%d\n",
                label, outcome.hits.size(),
                static_cast<long long>(outcome.progress.processedRegions),
                static_cast<long long>(outcome.progress.totalRegions),
                outcome.progress.completed ? 1 : 0, outcome.cancelled ? 1 : 0,
                outcome.coverage.valid ? 1 : 0, outcome.coverage.count,
                outcome.coverage.totalHuts);
}

SearchOutcome searchAt(std::int64_t seed, std::int64_t cx, std::int64_t cz, std::int64_t radius,
                       int threshold = -40, int threads = 1, int versionId = kJavaDefaultId) {
    SearchConfig cfg = defaultSearchConfig();
    cfg.seed = seed;
    cfg.centerX = cx;
    cfg.centerZ = cz;
    cfg.radius = radius;
    cfg.lowYThreshold = threshold;
    cfg.threads = threads;
    cfg.versionId = versionId;
    return runSearch(cfg);
}

SearchOutcome bedrockSearch(std::int64_t seed, int versionId, std::int64_t cx, std::int64_t cz,
                            std::int64_t radius, int simDistance = 8, int threads = 1) {
    SearchConfig cfg = defaultSearchConfig();
    cfg.seed = seed;
    cfg.platform = Platform::Bedrock;
    cfg.versionId = versionId;
    cfg.centerX = cx;
    cfg.centerZ = cz;
    cfg.radius = radius;
    cfg.bedrockSimDistance = simDistance;
    cfg.threads = threads;
    return runSearch(cfg);
}

bool sameHits(const std::vector<SearchHit>& a, const std::vector<SearchHit>& b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (a[i].approxY != b[i].approxY || a[i].x != b[i].x || a[i].z != b[i].z) return false;
    }
    return true;
}

bool sameHuts(const std::vector<BedrockHut>& a, const std::vector<BedrockHut>& b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (a[i].x != b[i].x || a[i].z != b[i].z) return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// Seed parsing / SearchConfig / centre-radius clipping and region math
// ---------------------------------------------------------------------------
void testSeedParsingAndConfig() {
    std::int64_t seed = 0;
    EXPECT(parseSeed("-143551518615525778", seed));
    EXPECT_EQ(seed, -143551518615525778LL);
    EXPECT(parseSeed(" 123 ", seed) && seed == 123);
    EXPECT(parseSeed("\t+42\r\n", seed) && seed == 42);
    EXPECT(parseSeed("00012", seed) && seed == 12);
    EXPECT(parseSeed("-0", seed) && seed == 0);

    EXPECT(parseSeed("-9223372036854775808", seed));
    EXPECT_EQ(seed, std::numeric_limits<std::int64_t>::min());
    EXPECT(parseSeed("9223372036854775807", seed));
    EXPECT_EQ(seed, std::numeric_limits<std::int64_t>::max());
    EXPECT(!parseSeed("9223372036854775808", seed));
    EXPECT(!parseSeed("-9223372036854775809", seed));

    EXPECT(!parseSeed("", seed));
    EXPECT(!parseSeed("  ", seed));
    EXPECT(!parseSeed("12x", seed));
    EXPECT(!parseSeed("abc", seed));
    EXPECT(!parseSeed("1 2", seed));
    EXPECT(!parseSeed("1.5", seed));
    EXPECT(!parseSeed("0x10", seed));
    EXPECT(!parseSeed("1e3", seed));
    EXPECT(!parseSeed("+", seed));
    EXPECT(!parseSeed("-", seed));
    EXPECT(!parseSeed("--1", seed));
    EXPECT(!parseSeed("+ 42", seed));
    EXPECT(!parseSeed("12\n34", seed));

    // parseBlockInt accepts the same integer grammar (used for centre/radius).
    std::int64_t block = 0;
    EXPECT(parseBlockInt("-30000000", block) && block == -30000000);
    EXPECT(parseBlockInt("+262144", block) && block == 262144);
    EXPECT(!parseBlockInt("1.5", block));
    EXPECT(!parseBlockInt("", block));

    // ---- default config ---------------------------------------------------
    SearchConfig cfg = defaultSearchConfig();
    EXPECT_EQ(cfg.seed, 0);
    EXPECT(cfg.platform == Platform::Java);
    EXPECT_EQ(cfg.versionId, kJavaDefaultId);
    EXPECT_EQ(cfg.centerX, 0);
    EXPECT_EQ(cfg.centerZ, 0);
    EXPECT_EQ(cfg.radius, kDefaultRadius);
    EXPECT_EQ(cfg.lowYThreshold, -40);
    EXPECT_EQ(cfg.threads, 0);
    EXPECT_EQ(cfg.bedrockSimDistance, kDefaultBedrockSimDistance);
    EXPECT_EQ(cfg.bedrockSimDistance, 4);  // v0.3: in-game Bedrock default
    EXPECT(validateSearchConfig(cfg));
    EXPECT_EQ(radiusMaxForPlatform(Platform::Java), 30000000);
    EXPECT_EQ(radiusMaxForPlatform(Platform::Bedrock), 2097152);
    EXPECT_EQ(simDistanceForConfig(cfg), 4);
    {
        SearchConfig s = cfg;
        s.bedrockSimDistance = 0;
        EXPECT_EQ(simDistanceForConfig(s), 4);
        s.bedrockSimDistance = 99;
        EXPECT_EQ(simDistanceForConfig(s), 12);
        s.bedrockSimDistance = -7;
        EXPECT_EQ(simDistanceForConfig(s), 4);
    }

    // Default square: +/-262144 blocks inclusive -> 524289 blocks per side and
    // regions -512..512 (1025^2 = 1,050,625), NOT the v0.2 region rectangle.
    {
        const BlockBounds b = effectiveSearchBounds(cfg);
        EXPECT(b.valid());
        EXPECT_EQ(b.minX, -262144);
        EXPECT_EQ(b.maxX, 262144);
        EXPECT_EQ(b.minZ, -262144);
        EXPECT_EQ(b.maxZ, 262144);
        EXPECT_EQ(b.width(), 524289);
        EXPECT_EQ(b.height(), 524289);
        int mnx = 0, mxx = 0, mnz = 0, mxz = 0;
        computeRegionBounds(b, mnx, mxx, mnz, mxz);
        EXPECT_EQ(mnx, -512);
        EXPECT_EQ(mxx, 512);
        EXPECT_EQ(mnz, -512);
        EXPECT_EQ(mxz, 512);
        EXPECT_EQ(regionCount(cfg), 1050625LL);
        EXPECT_EQ(countRegions(b), 1050625LL);
    }

    // A zero radius is valid and covers exactly the centre block.
    {
        SearchConfig p = cfg;
        p.centerX = 15008;
        p.centerZ = -2784;
        p.radius = 0;
        EXPECT(validateSearchConfig(p));
        const BlockBounds b = effectiveSearchBounds(p);
        EXPECT_EQ(b.minX, 15008);
        EXPECT_EQ(b.maxX, 15008);
        EXPECT_EQ(b.minZ, -2784);
        EXPECT_EQ(b.maxZ, -2784);
        EXPECT_EQ(regionCount(p), 1LL);
        int mnx = 0, mxx = 0, mnz = 0, mxz = 0;
        computeRegionBounds(b, mnx, mxx, mnz, mxz);
        EXPECT_EQ(mnx, 29);
        EXPECT_EQ(mxx, 29);
        EXPECT_EQ(mnz, -6);
        EXPECT_EQ(mxz, -6);
    }

    // Region floor division across negative / positive boundaries.
    {
        int mnx = 0, mxx = 0, mnz = 0, mxz = 0;
        computeRegionBounds(BlockBounds{-1, 0, -1, 0}, mnx, mxx, mnz, mxz);
        EXPECT_EQ(mnx, -1);
        EXPECT_EQ(mxx, 0);
        EXPECT_EQ(mnz, -1);
        EXPECT_EQ(mxz, 0);
        EXPECT_EQ(countRegions(BlockBounds{-1, 0, -1, 0}), 4LL);
        EXPECT_EQ(countRegions(BlockBounds{0, 0, 0, 0}), 1LL);
        EXPECT_EQ(countRegions(BlockBounds{1, 0, 0, 0}), 0LL);
        computeRegionBounds(BlockBounds{}, mnx, mxx, mnz, mxz);
        EXPECT(mnx > mxx && mnz > mxz);
    }

    // ---- Java maximum radius: clipped to the +/-29,999,984 world border ---
    {
        SearchConfig c = cfg;
        c.radius = kJavaMaxRadius;
        EXPECT(validateSearchConfig(c));
        const BlockBounds b = effectiveSearchBounds(c);
        EXPECT_EQ(b.minX, -30000000);
        EXPECT_EQ(b.maxX, 30000000);
        EXPECT_EQ(b.minZ, -30000000);
        EXPECT_EQ(b.maxZ, 30000000);
        EXPECT_EQ(regionCount(c), 13733027344LL);
        int mnx = 0, mxx = 0, mnz = 0, mxz = 0;
        computeRegionBounds(b, mnx, mxx, mnz, mxz);
        EXPECT_EQ(mnx, -58594);
        EXPECT_EQ(mxx, 58593);
        EXPECT_EQ(mnz, -58594);
        EXPECT_EQ(mxz, 58593);

        // Centre on a world-border corner: the square is still clipped.
        SearchConfig corner = cfg;
        corner.centerX = -kWorldBorder;
        corner.centerZ = kWorldBorder;
        corner.radius = kJavaMaxRadius;
        EXPECT(validateSearchConfig(corner));
        const BlockBounds cb = effectiveSearchBounds(corner);
        EXPECT_EQ(cb.minX, -30000000);
        EXPECT_EQ(cb.maxX, 0);
        EXPECT_EQ(cb.minZ, 0);
        EXPECT_EQ(cb.maxZ, 30000000);
        EXPECT_EQ(regionCount(corner), 3433315430LL);
    }

    // ---- Bedrock maximum radius (2,097,152) --------------------------------
    {
        SearchConfig c = cfg;
        c.platform = Platform::Bedrock;
        c.versionId = defaultVersionId(Platform::Bedrock);
        c.radius = kBedrockMaxRadius;
        EXPECT(validateSearchConfig(c));
        const BlockBounds b = effectiveSearchBounds(c);
        EXPECT_EQ(b.minX, -2097152);
        EXPECT_EQ(b.maxX, 2097152);
        EXPECT_EQ(b.minZ, -2097152);
        EXPECT_EQ(b.maxZ, 2097152);
        EXPECT_EQ(regionCount(c), 67125249LL);
        int mnx = 0, mxx = 0, mnz = 0, mxz = 0;
        computeRegionBounds(b, mnx, mxx, mnz, mxz);
        EXPECT_EQ(mnx, -4096);
        EXPECT_EQ(mxx, 4096);
        EXPECT_EQ(mnz, -4096);
        EXPECT_EQ(mxz, 4096);
    }

    // Centre at the border plus small radius: bounds remain inside the border.
    {
        SearchConfig c = cfg;
        c.centerX = kWorldBorder;
        c.centerZ = -kWorldBorder;
        c.radius = 100;
        EXPECT(validateSearchConfig(c));
        const BlockBounds b = effectiveSearchBounds(c);
        EXPECT_EQ(b.minX, 29999900);
        EXPECT_EQ(b.maxX, 30000000);
        EXPECT_EQ(b.minZ, -30000000);
        EXPECT_EQ(b.maxZ, -29999900);
        EXPECT_EQ(regionCount(c), 1LL);
    }
    {
        SearchConfig c = cfg;
        c.centerX = kWorldBorder - 1000;
        c.radius = 5000;
        EXPECT(validateSearchConfig(c));
        const BlockBounds b = effectiveSearchBounds(c);
        EXPECT_EQ(b.minX, 29994000);
        EXPECT_EQ(b.maxX, 30000000);
        EXPECT_EQ(b.minZ, -5000);
        EXPECT_EQ(b.maxZ, 5000);
        EXPECT_EQ(regionCount(c), 240LL);
    }

    // ---- invalid configurations -------------------------------------------
    std::string reason;
    auto invalid = [&](SearchConfig bad, const char* what) {
        reason.clear();
        const bool ok = validateSearchConfig(bad, &reason);
        if (ok || reason.empty()) {
            std::fprintf(stderr, "FAIL expected invalid config: %s (reason=%s)\n", what,
                         reason.c_str());
            ++g_failures;
        }
        ++g_checks;
    };

    SearchConfig bad = cfg;
    bad.centerX = kWorldBorder + 1;
    invalid(bad, "centreX out of border");
    EXPECT(!effectiveSearchBounds(bad).valid());
    EXPECT_EQ(regionCount(bad), 0LL);

    bad = cfg;
    bad.centerX = -kWorldBorder - 1;
    invalid(bad, "centreX below -border");
    bad = cfg;
    bad.centerZ = kWorldBorder + 1;
    invalid(bad, "centreZ out of border");
    bad = cfg;
    bad.centerZ = -kWorldBorder - 1;
    invalid(bad, "centreZ below -border");

    bad = cfg;
    bad.radius = -1;
    invalid(bad, "negative radius");
    EXPECT(!effectiveSearchBounds(bad).valid());
    EXPECT_EQ(regionCount(bad), 0LL);

    bad = cfg;
    bad.radius = kJavaMaxRadius + 1;
    invalid(bad, "Java radius over 30M");

    bad = cfg;
    bad.platform = Platform::Bedrock;
    bad.versionId = defaultVersionId(Platform::Bedrock);
    bad.radius = kBedrockMaxRadius + 1;
    invalid(bad, "Bedrock radius over 2,097,152");

    bad = cfg;
    bad.platform = static_cast<Platform>(9);
    invalid(bad, "unknown platform");

    // versionId must exist in the registry and belong to the platform.
    bad = cfg;
    bad.versionId = 9999;
    invalid(bad, "unknown version id");
    bad = cfg;
    bad.versionId = 104;  // Bedrock group on a Java config
    invalid(bad, "cross-platform version id");
    bad = cfg;
    bad.platform = Platform::Bedrock;
    bad.versionId = 6;  // Java 26.4 group on a Bedrock config
    invalid(bad, "Java version on Bedrock config");
    bad = cfg;
    bad.platform = Platform::Bedrock;
    bad.versionId = defaultVersionId(Platform::Bedrock);
    EXPECT(validateSearchConfig(bad));  // all other defaults are valid for Bedrock

    bad = cfg;
    bad.lowYThreshold = -65;
    invalid(bad, "lowY below -64");
    bad.lowYThreshold = 321;
    invalid(bad, "lowY above 320");
    bad = cfg;
    bad.threads = -1;
    invalid(bad, "negative threads");
    bad = cfg;
    bad.bedrockSimDistance = kMinBedrockSimDistance - 1;
    invalid(bad, "sim distance below 4");
    bad = cfg;
    bad.bedrockSimDistance = kMaxBedrockSimDistance + 1;
    invalid(bad, "sim distance above 12");

    // Accepted boundary values.
    bad = cfg;
    bad.lowYThreshold = -64;
    EXPECT(validateSearchConfig(bad));
    bad.lowYThreshold = 320;
    EXPECT(validateSearchConfig(bad));
    bad = cfg;
    bad.threads = 0;
    EXPECT(validateSearchConfig(bad));
    bad.threads = 3;
    EXPECT(validateSearchConfig(bad));
    bad = cfg;
    bad.bedrockSimDistance = 4;
    EXPECT(validateSearchConfig(bad));
    bad.bedrockSimDistance = 12;
    EXPECT(validateSearchConfig(bad));
    bad = cfg;
    bad.centerX = kWorldBorder;
    bad.centerZ = -kWorldBorder;
    bad.radius = 0;
    EXPECT(validateSearchConfig(bad));
    EXPECT_EQ(regionCount(bad), 1LL);

    // tp formatting and app version.
    SearchHit hit;
    hit.approxY = -55;
    hit.x = 15008;
    hit.z = -2784;
    EXPECT(tpCommand(hit) == "/tp 15008 -55 -2784");
    SearchHit neg{-5, -12, 34};
    EXPECT(tpCommand(neg) == "/tp -12 -5 34");
    EXPECT(std::string(kAppVersion) == "0.5.15");
}

// ---------------------------------------------------------------------------
// Version registry: groups, labels, mappings, defaults
// ---------------------------------------------------------------------------
void testVersionRegistry() {
    const char* javaLabels[] = {"26.4–26.4.1", "26.3", "26.2", "1.21.6–26.1.2",
                                "1.21.5", "1.21.4", "1.21–1.21.3",
                                "1.20–1.20.6", "1.19.3–1.19.4",
                                "1.19–1.19.2", "1.18–1.18.2"};
    const int javaIds[] = {6, 0, 1, 2, 3, 4, 5, 7, 8, 9, 10};
    const int expectedJavaMc[] = {MC_26_4, MC_26_3, MC_26_2, MC_26_1,
                                  MC_1_21_5, MC_1_21_4, MC_1_21_3,
                                  MC_1_20_6, MC_1_19_4, MC_1_19_2, MC_1_18_2};
    const char* bedrockLabels[] = {
        "26.60–26.71", "26.40–26.52", "26.30–26.35", "26.20–26.23", "1.21.60–26.13",
        "1.21.50–1.21.51", "1.20–1.21.44", "1.19", "1.18", "1.16–1.17.41", "1.14",
        "1.7–1.13", "1.4–1.6", "1.2", "1.1", "1.0", "0.14–0.16"};

    // 11 Java groups (26.4 newest/default; B-003 adds 1.18–1.20.6)
    // + 17 Bedrock groups.
    EXPECT_EQ(allVersions().size(), 28);
    EXPECT_EQ(versionsForPlatform(Platform::Java).size(), 11);
    EXPECT_EQ(versionsForPlatform(Platform::Bedrock).size(), 17);

    std::vector<const VersionInfo*> java = versionsForPlatform(Platform::Java);
    for (int i = 0; i < 11; ++i) {
        const VersionInfo* v = java[static_cast<std::size_t>(i)];
        EXPECT(v != nullptr);
        if (!v) continue;
        EXPECT_EQ(v->id, javaIds[i]);
        EXPECT(v->platform == Platform::Java);
        EXPECT(std::string(v->label) == javaLabels[i]);
        EXPECT(!v->approximate);
        EXPECT(!v->legacySpawn);
        EXPECT_EQ(v->bedrockIndex, -1);
        EXPECT_EQ(v->javaMc, expectedJavaMc[i]);
        EXPECT(findVersion(javaIds[i]) == v);
    }
    // All Java biome groups must map to distinct MCVersion values (26.4 newest).
    for (int a = 0; a < 11; ++a) {
        for (int b = a + 1; b < 11; ++b) {
            EXPECT(java[static_cast<std::size_t>(a)]->javaMc !=
                   java[static_cast<std::size_t>(b)]->javaMc);
        }
    }
    EXPECT_EQ(defaultVersionId(Platform::Java), 6);
    EXPECT(std::string(findVersion(defaultVersionId(Platform::Java))->label) == "26.4–26.4.1");

    std::vector<const VersionInfo*> bedrock = versionsForPlatform(Platform::Bedrock);
    for (int i = 0; i < 17; ++i) {
        const VersionInfo* v = bedrock[static_cast<std::size_t>(i)];
        EXPECT(v != nullptr);
        if (!v) continue;
        EXPECT_EQ(v->id, 100 + i);
        EXPECT(v->platform == Platform::Bedrock);
        EXPECT(std::string(v->label) == bedrockLabels[i]);
        EXPECT_EQ(v->bedrockIndex, 16 - i);
        EXPECT_EQ(v->javaMc, 0);
        EXPECT((v->approximate ? 1 : 0) == (i == 16 ? 1 : 0));
        // 1.14 (id 110) and older use the legacy 24..54 spawn shell; 1.16–1.17.41
        // (id 109) and newer follow the simulation-distance model.
        EXPECT((v->legacySpawn ? 1 : 0) == (i >= 10 ? 1 : 0));
        EXPECT(findVersion(100 + i) == v);
        EXPECT(versionForBedrockIndex(16 - i) == v);
    }
    EXPECT_EQ(defaultVersionId(Platform::Bedrock), 100);
    EXPECT(std::string(findVersion(defaultVersionId(Platform::Bedrock))->label) ==
           "26.60–26.71");
    EXPECT(versionForBedrockIndex(-1) == nullptr);
    EXPECT(versionForBedrockIndex(17) == nullptr);
    EXPECT(findVersion(-1) == nullptr);
    EXPECT(findVersion(7) != nullptr);   // 1.20–1.20.6
    EXPECT(findVersion(8) != nullptr);   // 1.19.3–1.19.4
    EXPECT(findVersion(9) != nullptr);   // 1.19–1.19.2
    EXPECT(findVersion(10) != nullptr);  // 1.18–1.18.2
    EXPECT(findVersion(11) == nullptr);
    EXPECT(findVersion(99) == nullptr);
    EXPECT(findVersion(117) == nullptr);
    EXPECT(findVersion(9999) == nullptr);
    EXPECT(findVersion(6) != nullptr);
    EXPECT(versionsForPlatform(static_cast<Platform>(7)).empty());

    // Factory honours platform/version membership.
    WorldGenSettings ws;
    EXPECT_EQ(ws.seed, 0);
    EXPECT(ws.platform == Platform::Java);
    EXPECT_EQ(ws.versionId, 6);  // Java 26.4, matches SearchConfig / registry default
    EXPECT_EQ(ws.bedrockSimDistance, kDefaultBedrockSimDistance);
    EXPECT(makeWorldGen(WorldGenSettings{1, Platform::Java, 100, 8}) == nullptr);
    EXPECT(makeWorldGen(WorldGenSettings{1, Platform::Java, 7, 8}) != nullptr);
    EXPECT(makeWorldGen(WorldGenSettings{1, Platform::Java, 10, 8}) != nullptr);
    EXPECT(makeWorldGen(WorldGenSettings{1, Platform::Bedrock, 0, 8}) == nullptr);
    EXPECT(makeWorldGen(WorldGenSettings{1, Platform::Java, 9999, 8}) == nullptr);
    EXPECT(makeWorldGen(WorldGenSettings{1, Platform::Java, 6, 8}) != nullptr);
    EXPECT(makeWorldGen(WorldGenSettings{1, Platform::Java, 5, 8}) != nullptr);
    EXPECT(makeWorldGen(WorldGenSettings{1, Platform::Bedrock, 104, 8}) != nullptr);
    EXPECT(bedrockRuntimeAvailable());
    EXPECT(makeWorldGen(WorldGenSettings{1, Platform::Bedrock, 116, 8}) != nullptr);

    // Convenience Java overloads follow the registry.
    {
        auto def = makeCubiomesWorldGen(kKnownSeed);
        auto* cd = dynamic_cast<CubiomesWorldGen*>(def.get());
        // Convenience overload now follows the registry default (26.4); the
        // explicit version overloads resolve their own registry entry.
        EXPECT(cd != nullptr);
        if (cd) EXPECT(cd->javaMc() == MC_26_4);
        auto v5 = makeCubiomesWorldGenForVersion(kKnownSeed, 5);
        auto* c5 = dynamic_cast<CubiomesWorldGen*>(v5.get());
        EXPECT(c5 != nullptr && c5->javaMc() == MC_1_21_3);
        auto v6 = makeCubiomesWorldGenForVersion(kKnownSeed, 6);
        auto* c6 = dynamic_cast<CubiomesWorldGen*>(v6.get());
        EXPECT(c6 != nullptr && c6->javaMc() == MC_26_4);
        auto v7 = makeCubiomesWorldGenForVersion(kKnownSeed, 7);
        auto* c7 = dynamic_cast<CubiomesWorldGen*>(v7.get());
        EXPECT(c7 != nullptr && c7->javaMc() == MC_1_20_6);
        auto v10 = makeCubiomesWorldGenForVersion(kKnownSeed, 10);
        auto* c10 = dynamic_cast<CubiomesWorldGen*>(v10.get());
        EXPECT(c10 != nullptr && c10->javaMc() == MC_1_18_2);
        EXPECT(makeCubiomesWorldGenForVersion(kKnownSeed, 104) == nullptr);
        EXPECT(makeCubiomesWorldGenForVersion(kKnownSeed, 9999) == nullptr);
    }
}

// ---------------------------------------------------------------------------
// Java version groups: structure position, swamp gate, estimate, biome sample
// ---------------------------------------------------------------------------
void testJavaVersionGroups() {
    for (const VersionInfo* vi : versionsForPlatform(Platform::Java)) {
        const int id = vi->id;
        auto g = makeWorldGen(WorldGenSettings{kKnownSeed, Platform::Java, id, 8});
        EXPECT(g != nullptr);
        if (!g) continue;
        auto* cg = dynamic_cast<CubiomesWorldGen*>(g.get());
        EXPECT(cg != nullptr);
        if (cg) EXPECT_EQ(cg->javaMc(), vi->javaMc);

        const StructurePosition p = g->structurePosition(29, -6);
        EXPECT_EQ(p.x, 15008);
        EXPECT_EQ(p.z, -2784);
        EXPECT(g->isViableSwampHut(p.x, p.z));

        const int exact = g->estimateFrameY(p.x, p.z);
        EXPECT_EQ(exact, -55);
        EXPECT(std::abs(exact - kKnown[1].trueY) <= 12);
        // A hit for lowYThreshold=-40: early-stop must return the exact value.
        EXPECT_EQ(g->estimateFrameY(p.x, p.z, -40), exact);
        EXPECT_EQ(g->estimateFrameY(p.x, p.z, 0x7fffffff), exact);
        // Not a hit at -56: any value > -56 is permissible.
        const int early56 = g->estimateFrameY(p.x, p.z, -56);
        EXPECT(early56 > -56);

        // Map biome sample at the known hut is swamp in every Java group.
        const int biome = g->biomeAt(p.x + 4, 63, p.z + 4);
        EXPECT_EQ(biome, 6);
        EXPECT(std::string(biomeName(biome)) == "swamp");
        // v0.2's swamp gate sample height is also swamp for this point.
        EXPECT(g->biomeAt(p.x + 8, 79, p.z + 8) == 6);
    }
}

// ---------------------------------------------------------------------------
// Known 11 points: structure position + biome gate + estimate regression
// ---------------------------------------------------------------------------
void testKnownPointsAndEstimate() {
    auto g = makeWorldGen(WorldGenSettings{kKnownSeed, Platform::Java, kJavaDefaultId, 8});
    EXPECT(g != nullptr);
    if (!g) return;

    int positioned = 0, viable = 0;
    for (const Known& k : kKnown) {
        const int rx = floorDiv(k.x, 512);
        const int rz = floorDiv(k.z, 512);
        const StructurePosition p = g->structurePosition(rx, rz);
        if (p.x == k.x && p.z == k.z) ++positioned;
        if (g->isViableSwampHut(k.x, k.z)) ++viable;
    }
    std::printf("known points: structurePosition ok=%d/11, biome viable=%d/11\n", positioned,
                viable);
    EXPECT_EQ(positioned, 11);
    EXPECT_EQ(viable, 11);

    // Candidate of region (0,0) is not swamp: search must filter it even at a
    // permissive threshold (checks the biome gate, not just low-Y).
    const StructurePosition nonSwamp = g->structurePosition(0, 0);
    EXPECT(!g->isViableSwampHut(nonSwamp.x, nonSwamp.z));
    {
        SearchOutcome o = searchAt(kKnownSeed, nonSwamp.x, nonSwamp.z, 0, 320, 1);
        EXPECT(o.error == SearchError::None);
        EXPECT(o.progress.completed);
        EXPECT(!o.cancelled);
        EXPECT_EQ(o.progress.totalRegions, 1);
        EXPECT_EQ(o.progress.processedRegions, 1);
        EXPECT_EQ(o.hits.size(), 0);
        std::printf("  non-swamp candidate (%d,%d) in region (0,0) filtered; hits=%zu\n",
                    nonSwamp.x, nonSwamp.z, o.hits.size());
    }

    // ---- approximate Y regression -----------------------------------------
    int exact = 0, withinOne = 0, withinTen = 0;
    for (const Known& k : kKnown) {
        const int approx = g->estimateFrameY(k.x, k.z);
        const int diff = approx - k.trueY;
        std::printf("  known (%d,%d): trueY=%d approxFootprint=%d diff=%+d\n", k.x, k.z,
                    k.trueY, approx, diff);
        EXPECT_EQ(approx, k.approxY);
        EXPECT(std::abs(diff) <= 12);
        if (diff == 0) ++exact;
        if (std::abs(diff) <= 1) ++withinOne;
        if (std::abs(diff) <= 10) ++withinTen;
        // Every reference point is a low-Y hit (all approx <= -40): the
        // early-stop variant must equal exact for hits.
        EXPECT_EQ(g->estimateFrameY(k.x, k.z, -40), approx);
        EXPECT_EQ(g->estimateFrameY(k.x, k.z, 0x7fffffff), approx);
        EXPECT(g->estimateFrameY(k.x, k.z, k.approxY - 1) > k.approxY - 1);
    }
    std::printf("known points: exact=%d/11 within1=%d/11 within10=%d/11\n", exact, withinOne,
                withinTen);
    EXPECT_EQ(exact, 8);
    EXPECT_EQ(withinOne, 10);
    EXPECT_EQ(withinTen, 11);
    EXPECT_EQ(g->estimateFrameY(kKnown[10].x, kKnown[10].z) - kKnown[10].trueY, -9);
}

// ---------------------------------------------------------------------------
// Early-stop correctness across a wider candidate window
// ---------------------------------------------------------------------------
void testEarlyStopCorrectness() {
    auto g = makeWorldGen(WorldGenSettings{kKnownSeed, Platform::Java, kJavaDefaultId, 8});
    EXPECT(g != nullptr);
    if (!g) return;

    // Window rx 24..34, rz -12..0: measured 10 swamp candidates, 1 low-Y hit.
    int viable = 0, hits = 0, earlyTriggered = 0, mismatches = 0;
    for (int rz = -12; rz <= 0; ++rz) {
        for (int rx = 24; rx <= 34; ++rx) {
            const StructurePosition p = g->structurePosition(rx, rz);
            if (!g->isViableSwampHut(p.x, p.z)) continue;
            ++viable;
            const int exactY = g->estimateFrameY(p.x, p.z);
            const int early = g->estimateFrameY(p.x, p.z, -40);
            const int exactEarly320 = g->estimateFrameY(p.x, p.z, 320);
            if (exactEarly320 != exactY) {
                ++mismatches;
                std::fprintf(stderr, "FAIL early(320) != exact at (%d,%d): %d vs %d\n", p.x,
                             p.z, exactEarly320, exactY);
            }
            if (exactY <= -40) {
                ++hits;
                if (early != exactY) {
                    ++mismatches;
                    std::fprintf(stderr, "FAIL hit early mismatch (%d,%d): exact=%d early=%d\n",
                                 p.x, p.z, exactY, early);
                }
            } else {
                if (early != exactY) ++earlyTriggered;
                // Non-hits may be cut short; the returned value must prove it
                // is not a hit (> threshold), and anything other than exact
                // must be threshold+1 from the early exit.
                if (early <= -40 || (early != exactY && early != -39)) {
                    ++mismatches;
                    std::fprintf(stderr, "FAIL bad early non-hit (%d,%d): exact=%d early=%d\n",
                                 p.x, p.z, exactY, early);
                }
            }
        }
    }
    std::printf("early-stop window (11x13 regions): viable=%d hits=%d earlyTriggered=%d mismatches=%d\n",
                viable, hits, earlyTriggered, mismatches);
    EXPECT_EQ(viable, 10);
    EXPECT_EQ(hits, 1);
    EXPECT_EQ(earlyTriggered, 9);
    EXPECT_EQ(mismatches, 0);

}

// ---------------------------------------------------------------------------
// End-to-end: every known point found via a centre/radius=0 search
// ---------------------------------------------------------------------------
void testKnownRegionsEndToEnd() {
    auto g = makeWorldGen(WorldGenSettings{kKnownSeed, Platform::Java, kJavaDefaultId, 8});
    EXPECT(g != nullptr);
    int matched = 0;
    const auto startAll = std::chrono::steady_clock::now();
    for (const Known& k : kKnown) {
        SearchConfig cfg = defaultSearchConfig();
        cfg.seed = kKnownSeed;
        cfg.centerX = k.x;
        cfg.centerZ = k.z;
        cfg.radius = 0;
        cfg.threads = 1;
        EXPECT_EQ(regionCount(cfg), 1LL);
        const SearchOutcome outcome = runSearch(cfg);
        EXPECT(outcome.error == SearchError::None);
        EXPECT(!outcome.cancelled);
        EXPECT(outcome.progress.completed);
        EXPECT_EQ(outcome.progress.processedRegions, 1);
        EXPECT_EQ(outcome.progress.totalRegions, 1);
        EXPECT_EQ(outcome.progress.hits, 1);
        EXPECT(!outcome.progress.coveragePhase);
        EXPECT_EQ(outcome.hits.size(), 1);
        if (outcome.hits.size() == 1) {
            const SearchHit& h = outcome.hits[0];
            EXPECT_EQ(h.approxY, k.trueY);
            EXPECT_EQ(h.x, k.x);
            EXPECT_EQ(h.z, k.z);
            EXPECT(tpCommand(h) == "/tp " + std::to_string(k.x) + " " +
                                       std::to_string(k.trueY) + " " + std::to_string(k.z));
            if (h.x == k.x && h.z == k.z && h.approxY == k.trueY) ++matched;
        }
    }
    std::printf("known regions end-to-end (centre=hit, r=0): matched=%d/11 elapsed=%.2fs\n",
                matched, elapsedSince(startAll));
    EXPECT_EQ(matched, 11);

    // Immediate neighbours of (29,-6) contain no low-Y hit; put the centre on
    // each neighbour's structure candidate with radius 0 so only that region is
    // enumerated and the origin is exactly on the boundary.
    int excludedNeighbours = 0;
    const int nbr[3][2] = {{28, -6}, {29, -7}, {30, -6}};
    for (const auto& rc : nbr) {
        const StructurePosition p = g->structurePosition(rc[0], rc[1]);
        SearchConfig cfg = defaultSearchConfig();
        cfg.seed = kKnownSeed;
        cfg.centerX = p.x;
        cfg.centerZ = p.z;
        cfg.radius = 0;
        cfg.threads = 1;
        const SearchOutcome outcome = runSearch(cfg);
        EXPECT(outcome.error == SearchError::None);
        EXPECT(outcome.progress.completed);
        EXPECT_EQ(outcome.progress.processedRegions, 1);
        EXPECT_EQ(outcome.hits.size(), 0);
        if (outcome.hits.empty()) ++excludedNeighbours;
    }
    EXPECT_EQ(excludedNeighbours, 3);
}

// ---------------------------------------------------------------------------
// Centre/radius boundary inclusion: |x-cx| <= R and |z-cz| <= R are inclusive
// ---------------------------------------------------------------------------
void testCenterRadiusBoundaries() {
    // (15008,-2784) is the low-Y hit of region (29,-6).
    struct Case {
        const char* name;
        long long cx, cz, radius;
        int expectHits;
        long long expectRegions;
    };
    const Case cases[] = {
        {"centre on hit r=0", 15008, -2784, 0, 1, 1},
        {"x max boundary included", 14908, -2784, 100, 1, 2},
        {"x max boundary excluded", 14908, -2784, 99, 0, 2},
        {"x min boundary included", 15108, -2784, 100, 1, 1},
        {"x min boundary excluded", 15108, -2784, 99, 0, 1},
        {"z max boundary included", 15008, -2884, 100, 1, 1},
        {"z max boundary excluded", 15008, -2884, 99, 0, 1},
        {"z min boundary included", 15008, -2684, 100, 1, 1},
        {"z min boundary excluded", 15008, -2684, 99, 0, 1},
        {"corner max/max included", 14908, -2884, 100, 1, 2},
        {"corner min/min included", 15108, -2684, 100, 1, 1},
        {"positive-x only misses", 14008, -2784, 100, 0, 1},
    };
    for (const Case& c : cases) {
        const SearchConfig cfg = [&] {
            SearchConfig s = defaultSearchConfig();
            s.seed = kKnownSeed;
            s.centerX = c.cx;
            s.centerZ = c.cz;
            s.radius = c.radius;
            s.threads = 1;
            return s;
        }();
        EXPECT(validateSearchConfig(cfg));
        EXPECT_EQ(regionCount(cfg), c.expectRegions);
        const SearchOutcome o = runSearch(cfg);
        EXPECT(o.error == SearchError::None);
        EXPECT(o.progress.completed);
        EXPECT_EQ(o.progress.processedRegions, c.expectRegions);
        EXPECT_EQ(o.progress.totalRegions, c.expectRegions);
        if (static_cast<int>(o.hits.size()) != c.expectHits) {
            std::fprintf(stderr, "FAIL boundary case '%s': hits=%zu expected=%d\n", c.name,
                         o.hits.size(), c.expectHits);
        }
        EXPECT_EQ(static_cast<int>(o.hits.size()), c.expectHits);
        for (const SearchHit& h : o.hits) {
            EXPECT(h.x >= cfg.centerX - cfg.radius && h.x <= cfg.centerX + cfg.radius);
            EXPECT(h.z >= cfg.centerZ - cfg.radius && h.z <= cfg.centerZ + cfg.radius);
            EXPECT(std::llabs((long long)h.x - cfg.centerX) <= cfg.radius);
            EXPECT(std::llabs((long long)h.z - cfg.centerZ) <= cfg.radius);
        }
    }
}

// ---------------------------------------------------------------------------
// Small range search: 401x401 regions, known hit + progress callbacks
// ---------------------------------------------------------------------------
void testSearchSmallRange() {
    SearchConfig config = defaultSearchConfig();
    config.seed = kKnownSeed;
    config.centerX = 0;
    config.centerZ = 0;
    config.radius = 102400;  // blocks -> regions -200..200 (160,801)
    config.threads = 0;
    EXPECT_EQ(regionCount(config), 160801LL);

    ProgressLog log;
    const auto start = std::chrono::steady_clock::now();
    const SearchOutcome outcome = runSearch(config, nullptr,
                                            [&log](const SearchProgress& p) { log.add(p); });
    const double elapsed = elapsedSince(start);
    std::printf("small search centre 0 r=102400: hits=%zu elapsed=%.2fs processed=%lld/%lld\n",
                outcome.hits.size(), elapsed,
                static_cast<long long>(outcome.progress.processedRegions),
                static_cast<long long>(outcome.progress.totalRegions));
    EXPECT(outcome.error == SearchError::None);
    EXPECT(!outcome.cancelled);
    EXPECT(outcome.progress.completed);
    EXPECT(!outcome.progress.cancelled);
    EXPECT(!outcome.progress.coveragePhase);
    EXPECT_EQ(outcome.progress.processedRegions, 160801LL);
    EXPECT_EQ(outcome.progress.totalRegions, 160801LL);
    EXPECT_EQ(outcome.progress.hits, 1);
    EXPECT_EQ(outcome.hits.size(), 1);
    EXPECT(outcome.config.seed == config.seed && outcome.config.centerX == config.centerX &&
           outcome.config.centerZ == config.centerZ && outcome.config.radius == config.radius &&
           outcome.config.versionId == config.versionId);
    if (!outcome.hits.empty()) {
        EXPECT_EQ(outcome.hits[0].approxY, -54);
        EXPECT_EQ(outcome.hits[0].x, 15008);
        EXPECT_EQ(outcome.hits[0].z, -2784);
        EXPECT(tpCommand(outcome.hits[0]) == "/tp 15008 -54 -2784");
    }

    const std::vector<SearchProgress> events = log.snapshot();
    EXPECT(!log.overlapped.load());
    EXPECT(events.size() >= 2);
    for (std::size_t i = 0; i < events.size(); ++i) {
        EXPECT_EQ(events[i].totalRegions, 160801LL);
        EXPECT(events[i].processedRegions >= 0);
        EXPECT(events[i].processedRegions <= events[i].totalRegions);
        EXPECT(events[i].hits >= 0);
        if (i + 1 < events.size()) {
            EXPECT(!events[i].completed);
            EXPECT(!events[i].cancelled);
            EXPECT(events[i].processedRegions <= events[i + 1].processedRegions);
            EXPECT(events[i].hits <= events[i + 1].hits);
        }
    }
    if (!events.empty()) {
        const SearchProgress& last = events.back();
        EXPECT(last.completed);
        EXPECT(!last.cancelled);
        EXPECT(!last.coveragePhase);
        EXPECT_EQ(last.processedRegions, 160801LL);
        EXPECT_EQ(last.hits, 1);
        EXPECT_EQ(last.processedRegions, outcome.progress.processedRegions);
        EXPECT_EQ(last.hits, outcome.progress.hits);
    }
    std::printf("  progress callbacks=%zu (final completed=%d)\n", events.size(),
                events.empty() ? 0 : (events.back().completed ? 1 : 0));

    // No-hit seed over the same square: 0 hits, clean completion.
    {
        SearchConfig nh = config;
        nh.seed = 123456789;
        nh.threads = 4;
        const SearchOutcome o = runSearch(nh);
        std::printf("no-hit seed 123456789 centre 0 r=102400: hits=%zu processed=%lld/%lld\n",
                    o.hits.size(), static_cast<long long>(o.progress.processedRegions),
                    static_cast<long long>(o.progress.totalRegions));
        EXPECT(o.error == SearchError::None);
        EXPECT(!o.cancelled);
        EXPECT(o.progress.completed);
        EXPECT_EQ(o.progress.totalRegions, 160801LL);
        EXPECT_EQ(o.progress.processedRegions, 160801LL);
        EXPECT_EQ(o.progress.hits, 0);
        EXPECT(o.hits.empty());
    }
}

// ---------------------------------------------------------------------------
// Thread-count independence + deterministic (approxY, x, z) ordering
// ---------------------------------------------------------------------------
void testThreadConsistencyAndSorting() {
    SearchConfig base = defaultSearchConfig();
    base.seed = kKnownSeed;
    base.centerX = 0;
    base.centerZ = 0;
    base.radius = 10239;  // blocks -> regions -20..19 (1,600)
    base.lowYThreshold = 320;
    base.maxResults = 0;  // this test expects all 33 hits
    EXPECT_EQ(regionCount(base), 1600LL);

    const int threadCounts[3] = {1, 4, 12};
    SearchOutcome runs[3];
    double seconds[3] = {0.0, 0.0, 0.0};
    for (int i = 0; i < 3; ++i) {
        SearchConfig cfg = base;
        cfg.threads = threadCounts[i];
        const auto start = std::chrono::steady_clock::now();
        runs[i] = runSearch(cfg);
        seconds[i] = elapsedSince(start);
        EXPECT(runs[i].error == SearchError::None);
        EXPECT(!runs[i].cancelled);
        EXPECT(runs[i].progress.completed);
        EXPECT_EQ(runs[i].progress.processedRegions, 1600LL);
        EXPECT_EQ(runs[i].hits.size(), 33);
        std::printf("threads=%2d: hits=%zu elapsed=%.3fs\n", threadCounts[i], runs[i].hits.size(),
                    seconds[i]);
    }
    EXPECT_EQ(runs[0].hits.size(), 33);

    const auto keyLess = [](const SearchHit& a, const SearchHit& b) {
        if (a.approxY != b.approxY) return a.approxY < b.approxY;
        if (a.x != b.x) return a.x < b.x;
        return a.z < b.z;
    };

    for (int t = 1; t < 3; ++t) {
        EXPECT_EQ(runs[t].hits.size(), runs[0].hits.size());
        const std::size_t n = std::min(runs[0].hits.size(), runs[t].hits.size());
        int equalPrefix = 0;
        for (std::size_t i = 0; i < n; ++i) {
            if (runs[t].hits[i].approxY == runs[0].hits[i].approxY &&
                runs[t].hits[i].x == runs[0].hits[i].x &&
                runs[t].hits[i].z == runs[0].hits[i].z) {
                ++equalPrefix;
            } else {
                std::fprintf(stderr, "FAIL thread %d hit[%zu] differs\n", threadCounts[t], i);
                ++g_failures;
                break;
            }
        }
        EXPECT_EQ(equalPrefix, n);
    }

    auto world = makeWorldGen(WorldGenSettings{kKnownSeed, Platform::Java, kJavaDefaultId, 8});
    EXPECT(world != nullptr);
    if (!world) return;
    std::vector<SearchHit> sorted = runs[0].hits;
    std::sort(sorted.begin(), sorted.end(), keyLess);
    int sortedOk = 0, derivedOk = 0, inBounds = 0;
    for (std::size_t i = 0; i < runs[0].hits.size(); ++i) {
        if (runs[0].hits[i].approxY == sorted[i].approxY && runs[0].hits[i].x == sorted[i].x &&
            runs[0].hits[i].z == sorted[i].z) {
            ++sortedOk;
        }
        const SearchHit& h = runs[0].hits[i];
        if (std::llabs((long long)h.x - base.centerX) <= base.radius &&
            std::llabs((long long)h.z - base.centerZ) <= base.radius) {
            ++inBounds;
        }
        const int rx = floorDiv(h.x, 512);
        const int rz = floorDiv(h.z, 512);
        const StructurePosition pos = world->structurePosition(rx, rz);
        // Default 26.4 now uses the native predictor (exact gate/HPos); the
        // cubiomes world estimateY/isViable gate is no longer the authority.
        if (pos.x == h.x && pos.z == h.z && h.approxY <= base.lowYThreshold) {
            ++derivedOk;
        }
    }
    EXPECT_EQ(sortedOk, 33);
    EXPECT_EQ(inBounds, 33);
    EXPECT_EQ(derivedOk, 33);
    int uniqueOk = 0;
    for (std::size_t i = 1; i < runs[0].hits.size(); ++i) {
        if (keyLess(runs[0].hits[i - 1], runs[0].hits[i])) ++uniqueOk;
    }
    EXPECT_EQ(uniqueOk, 32);
    if (!runs[0].hits.empty()) {
        EXPECT_EQ(runs[0].hits.front().approxY, 63);
        EXPECT_EQ(runs[0].hits.front().x, -8560);
        EXPECT_EQ(runs[0].hits.front().z, 6416);
        EXPECT_EQ(runs[0].hits.back().approxY, 80);
        EXPECT_EQ(runs[0].hits.back().x, 5184);
        EXPECT_EQ(runs[0].hits.back().z, 7296);
    }

    int viableCount = 0;
    for (int rz = -20; rz <= 19; ++rz) {
        for (int rx = -20; rx <= 19; ++rx) {
            const StructurePosition pos = world->structurePosition(rx, rz);
            if (world->isViableSwampHut(pos.x, pos.z)) ++viableCount;
        }
    }
    EXPECT_EQ(viableCount, 33);
    std::printf("patch regions -20..19: viable candidates=%d, hits=%zu, ordering/thread consistency ok\n",
                viableCount, runs[0].hits.size());
}

// ---------------------------------------------------------------------------
// Java search modes / Y range / display cap (two-tier + range fields)
// ---------------------------------------------------------------------------
void testJavaRangeModesAndLimits() {
    // validation of the new Java-only fields
    {
        SearchConfig c = defaultSearchConfig();
        c.lowYMin = 0;
        c.lowYThreshold = -40;
        EXPECT(!validateSearchConfig(c));
        c = defaultSearchConfig();
        c.maxResults = -1;
        EXPECT(!validateSearchConfig(c));
        c = defaultSearchConfig();
        c.javaSearchMode = 2;
        EXPECT(!validateSearchConfig(c));
    }

    SearchConfig base = defaultSearchConfig();
    base.seed = kKnownSeed;
    base.centerX = 15008;
    base.centerZ = -2784;
    base.radius = 0;
    base.threads = 1;
    const SearchOutcome normal = runSearch(base);
    EXPECT(normal.error == SearchError::None);
    EXPECT_EQ(normal.hits.size(), 1);
    if (!normal.hits.empty()) EXPECT_EQ(normal.hits[0].approxY, -54);

    // Y lower bound: target HPos is -54
    {
        SearchConfig c = base;
        c.lowYMin = -53;
        const SearchOutcome o = runSearch(c);
        EXPECT(o.error == SearchError::None);
        EXPECT(o.progress.completed);
        EXPECT(o.hits.empty());
        c.lowYMin = -54;
        const SearchOutcome o2 = runSearch(c);
        EXPECT_EQ(o2.hits.size(), 1);
        if (!o2.hits.empty()) EXPECT_EQ(o2.hits[0].approxY, -54);
    }

    // Y upper bound is inclusive and editable (default -40; target HPos is -54)
    {
        SearchConfig c = base;
        c.lowYThreshold = -55;
        EXPECT(validateSearchConfig(c));
        const SearchOutcome o = runSearch(c);
        EXPECT(o.error == SearchError::None && o.progress.completed);
        EXPECT(o.hits.empty());
        c.lowYThreshold = -54;
        const SearchOutcome o2 = runSearch(c);
        EXPECT_EQ(o2.hits.size(), 1);
        if (!o2.hits.empty()) EXPECT_EQ(o2.hits[0].approxY, -54);
        c = defaultSearchConfig();
        c.lowYThreshold = -65;
        EXPECT(!validateSearchConfig(c));
        c = defaultSearchConfig();
        c.lowYThreshold = 321;
        EXPECT(!validateSearchConfig(c));
        c = defaultSearchConfig();
        c.lowYMin = -30;
        c.lowYThreshold = -35;
        EXPECT(!validateSearchConfig(c));
        EXPECT_EQ(defaultSearchConfig().maxResults, 10);
    }

    // Exhaustive mode: single region runs through the lossless precheck path.
    {
        SearchConfig c = base;
        c.javaSearchMode = 1;
        const SearchOutcome o = runSearch(c);
        EXPECT(o.error == SearchError::None);
        EXPECT(o.progress.completed);
        EXPECT_EQ(o.progress.processedRegions, 1);
        EXPECT_EQ(o.hits.size(), 1);
        if (!o.hits.empty()) {
            EXPECT_EQ(o.hits[0].approxY, -54);
            EXPECT_EQ(o.hits[0].x, 15008);
            EXPECT_EQ(o.hits[0].z, -2784);
        }
    }

    // maxResults is a display cap after sorting; progress.hits keeps the total.
    {
        SearchConfig c = defaultSearchConfig();
        c.seed = kKnownSeed;
        c.centerX = 0;
        c.centerZ = 0;
        c.radius = 10239;
        c.lowYThreshold = 320;
        c.threads = 1;
        c.maxResults = 5;
        const SearchOutcome o = runSearch(c);
        EXPECT(o.error == SearchError::None);
        EXPECT(o.progress.completed);
        EXPECT_EQ(o.progress.hits, 33);
        EXPECT_EQ(o.hits.size(), 5);
        if (!o.hits.empty()) {
            EXPECT_EQ(o.hits.front().approxY, 63);
            EXPECT_EQ(o.hits.front().x, -8560);
            EXPECT_EQ(o.hits.front().z, 6416);
        }
    }
}

// Fast (lossy native discovery) vs full exhaustive (lossless precheck) oracle
// on feasible ranges: exhaustive must not miss anything; on these ranges fast
// currently finds exactly the same sets.
// v0.5.9 CPU fast gate: the staged climate accessors (one offset evaluation,
// lazy fields, y=0/z=0 Perlin specialisations and resolved noise handles) must
// return bit-identical float values to the original full-formula path.
void testFastClimateStagedEquivalence() {
    d263_init(kKnownSeed);
    struct Pt { int x, z; };
    const Pt pts[] = {
        {0, 0}, {56, 56}, {8, 0}, {0, 8}, {15008, -2784},
        {-2784, 15008}, {12345, -6789}, {-29999900, 29999900}, {262144, -262144},
    };
    for (const Pt& p : pts) {
        d263_climate_pos c;
        d263_climate_begin(p.x, p.z, &c);
        const float ero = d263_climate_erosion(&c);
        const float temp = d263_climate_temperature(&c);
        const float ridge = d263_climate_ridge(&c);
        const float cont = d263_climate_continent(&c);
        const float veg = d263_climate_vegetation(&c);
        // Original climate263(MODE_GET) formula, using the public generic
        // noise263 calls (not the fast handles/specialisations).
        const float sx = 4.0f * nz263_get("offset", (double)p.x * 0.25, 0.0, (double)p.z * 0.25);
        const float sz = 4.0f * nz263_get("offset", (double)p.z * 0.25, (double)p.x * 0.25, 0.0);
        const double x = (double)p.x * 0.25 + (double)sx;
        const double z = (double)p.z * 0.25 + (double)sz;
        const float eEro = nz263_get("erosion", x, 0.0, z);
        const float eTemp = nz263_get("temperature", x, 0.0, z);
        const float eRidge = nz263_get("ridge", x, 0.0, z);
        const float eCont = nz263_get("continentalness", x, 0.0, z);
        const float eVeg = nz263_get("vegetation", x, 0.0, z);
        // Re-request one field: memoisation must return the same bits.
        const float eroAgain = d263_climate_erosion(&c);
        EXPECT(std::memcmp(&ero, &eEro, sizeof(float)) == 0);
        EXPECT(std::memcmp(&temp, &eTemp, sizeof(float)) == 0);
        EXPECT(std::memcmp(&ridge, &eRidge, sizeof(float)) == 0);
        EXPECT(std::memcmp(&cont, &eCont, sizeof(float)) == 0);
        EXPECT(std::memcmp(&veg, &eVeg, sizeof(float)) == 0);
        EXPECT(std::memcmp(&ero, &eroAgain, sizeof(float)) == 0);
    }
    std::printf("staged climate equivalence: %zu coords x 5 fields bit-identical\n",
                sizeof(pts) / sizeof(pts[0]));
}

void testFastVsExhaustiveOracle() {
    struct Range { int cx; int cz; int radius; int threshold; std::size_t expected; };
    const Range ranges[] = {
        {15008, -2784, 4096, -40, 1},
        {0, 0, 10239, 320, 33},
        {15008, -2784, 10239, -40, 1},
    };
    for (const Range& r : ranges) {
        SearchConfig fast = defaultSearchConfig();
        fast.seed = kKnownSeed;
        fast.centerX = r.cx;
        fast.centerZ = r.cz;
        fast.radius = r.radius;
        fast.lowYThreshold = r.threshold;
        fast.threads = 1;
        fast.maxResults = 0;
        fast.javaSearchMode = 0;
        SearchConfig exhaustive = fast;
        exhaustive.javaSearchMode = 1;
        exhaustive.threads = 12;  // parallel exhaustive path (small ranges fall back to 1 thread)
        const SearchOutcome f = runSearch(fast);
        const SearchOutcome e = runSearch(exhaustive);
        EXPECT(f.error == SearchError::None && f.progress.completed);
        EXPECT(e.error == SearchError::None && e.progress.completed);
        EXPECT_EQ(e.hits.size(), r.expected);
        EXPECT_EQ(f.hits.size(), e.hits.size());
        bool identical = f.hits.size() == e.hits.size();
        for (std::size_t i = 0; identical && i < f.hits.size(); ++i) {
            identical = f.hits[i].approxY == e.hits[i].approxY &&
                        f.hits[i].x == e.hits[i].x && f.hits[i].z == e.hits[i].z &&
                        f.hits[i].earlyRiskFlags == e.hits[i].earlyRiskFlags &&
                        f.hits[i].hposRisk == e.hits[i].hposRisk;
        }
        EXPECT(identical);
        std::printf("fast vs exhaustive oracle: centre(%d,%d) r=%d thr=%d -> fast=%zu exhaustive=%zu identical=%d\n",
                    r.cx, r.cz, r.radius, r.threshold, f.hits.size(), e.hits.size(),
                    identical ? 1 : 0);
    }
}

// ---------------------------------------------------------------------------
// Bedrock spawn-shell model rules
// ---------------------------------------------------------------------------
void testGpuFastPath() {
    const auto info = witchfinder::java263::gpu::probe();
    SearchConfig cfg = defaultSearchConfig();
    cfg.seed = kKnownSeed;
    cfg.centerX = 15008;
    cfg.centerZ = -2784;
    cfg.radius = 4096;
    cfg.lowYThreshold = -40;
    cfg.maxResults = 0;
    cfg.threads = 12;
    cfg.gpuAccel = true;
    if (!info.available) {
        const SearchOutcome o = runSearch(cfg);
        EXPECT(o.error == SearchError::GpuUnavailable);
        EXPECT(!o.usedGpu);
        EXPECT(o.hits.empty());
        EXPECT(!o.progress.completed);
        SearchConfig cpuCfg = cfg;
        cpuCfg.gpuAccel = false;
        const SearchOutcome cpu = runSearch(cpuCfg);
        EXPECT(cpu.error == SearchError::None && cpu.progress.completed);
        EXPECT(!cpu.usedGpu);
        EXPECT_EQ(cpu.hits.size(), 1u);
        std::printf("GPU fast path: no usable OpenCL GPU -> GPU request rejected, no CPU fallback; explicit CPU path ok\n");
        return;
    }

    // A forced GPU failure must fail the job, never fall back to CPU.
    {
        _putenv_s("WF_GPU_FORCE_FAIL", "1");
        const SearchOutcome failed = runSearch(cfg);
        _putenv_s("WF_GPU_FORCE_FAIL", "");
        EXPECT(failed.error == SearchError::GpuFailure);
        EXPECT(!failed.usedGpu);
        EXPECT(failed.hits.empty());
        EXPECT(!failed.progress.completed);
        EXPECT(!failed.errorDetail.empty());
    }

    // Small oracle range: GPU fast must match CPU fast exactly.
    SearchConfig cpuCfg = cfg;
    cpuCfg.gpuAccel = false;
    const SearchOutcome cpu = runSearch(cpuCfg);
    const SearchOutcome gpu = runSearch(cfg);
    EXPECT(gpu.error == SearchError::None && gpu.progress.completed);
    EXPECT(gpu.usedGpu);
    EXPECT_EQ(gpu.hits.size(), 1u);
    EXPECT_EQ(gpu.hits.size(), cpu.hits.size());
    bool identical = gpu.hits.size() == cpu.hits.size();
    for (std::size_t i = 0; identical && i < gpu.hits.size(); ++i) {
        identical = gpu.hits[i].approxY == cpu.hits[i].approxY &&
                    gpu.hits[i].x == cpu.hits[i].x && gpu.hits[i].z == cpu.hits[i].z;
    }
    EXPECT(identical);
    EXPECT_EQ(gpu.progress.processedRegions, gpu.progress.totalRegions);

    // Default range: GPU fast vs CPU fast hit sets must be identical.
    SearchConfig range = defaultSearchConfig();
    range.seed = kKnownSeed;
    range.centerX = 0;
    range.centerZ = 0;
    range.radius = 262144;
    range.lowYThreshold = -40;
    range.threads = 12;
    range.maxResults = 0;
    range.gpuAccel = true;
    SearchConfig rangeCpu = range;
    rangeCpu.gpuAccel = false;
    const SearchOutcome cpuRange = runSearch(rangeCpu);
    const SearchOutcome gpuRange = runSearch(range);
    EXPECT(gpuRange.usedGpu);
    EXPECT_EQ(gpuRange.hits.size(), cpuRange.hits.size());
    bool rangeIdentical = gpuRange.hits.size() == cpuRange.hits.size();
    for (std::size_t i = 0; rangeIdentical && i < gpuRange.hits.size(); ++i) {
        rangeIdentical = gpuRange.hits[i].approxY == cpuRange.hits[i].approxY &&
                         gpuRange.hits[i].x == cpuRange.hits[i].x &&
                         gpuRange.hits[i].z == cpuRange.hits[i].z;
    }
    EXPECT(rangeIdentical);

    // Y max -30/-10 use the full GPU entrance+PSL+baseheight finalizer.
    SearchConfig highY = cfg;
    highY.lowYThreshold = -30;
    const SearchOutcome highYOut = runSearch(highY);
    EXPECT(highYOut.usedGpu);
    EXPECT_EQ(highYOut.hits.size(), 1u);
    // User-facing case: Y max = -10 on the default range uses the full GPU
    // entrance low-Y prefilter (not a GPU prefilter + huge CPU final_get).
    SearchConfig y10 = range;
    y10.lowYThreshold = -10;
    y10.gpuAccel = true;
    const SearchOutcome y10Out = runSearch(y10);
    EXPECT(y10Out.usedGpu);
    EXPECT_EQ(y10Out.hits.size(), 1u);
    // Small high-Y oracle range: generic GPU path (no entrance/PSL proxy).
    SearchConfig highOracle = defaultSearchConfig();
    highOracle.seed = kKnownSeed;
    highOracle.centerX = 0;
    highOracle.centerZ = 0;
    highOracle.radius = 10239;
    highOracle.lowYThreshold = 320;
    highOracle.threads = 12;
    highOracle.maxResults = 0;
    highOracle.gpuAccel = true;
    const SearchOutcome highOracleOut = runSearch(highOracle);
    EXPECT(highOracleOut.usedGpu);
    EXPECT_EQ(highOracleOut.hits.size(), 33u);
// Exhaustive mode is CPU-only and only warns (no refusal): a retained GPU
// preference is allowed, but the exhaustive run is not a GPU run
// (usedGpu=false, no GPU->CPU fallback interpretation).
SearchConfig exhaustive = cfg;
exhaustive.javaSearchMode = 1;
const SearchOutcome exhaustiveOut = runSearch(exhaustive);
EXPECT(exhaustiveOut.error == SearchError::None);
EXPECT(exhaustiveOut.progress.completed);
EXPECT(!exhaustiveOut.usedGpu);
EXPECT_EQ(exhaustiveOut.hits.size(), 1u);
SearchConfig exhaustiveCpu = exhaustive;
    exhaustiveCpu.gpuAccel = false;
    const SearchOutcome exhaustiveCpuOut = runSearch(exhaustiveCpu);
    EXPECT(exhaustiveCpuOut.error == SearchError::None);
    EXPECT(!exhaustiveCpuOut.usedGpu);
    EXPECT_EQ(exhaustiveCpuOut.hits.size(), 1u);
std::printf("GPU fast path: default/oracle/Y<=0 match CPU; forced GPU failure has no CPU fallback; exhaustive + retained GPU runs CPU-only\n");
}

void testBedrockSpawnModel() {
    // Modern, D=4: 24..44, no chunk constraint.
    for (int d : {4, 5, 8, 12}) {
        BedrockSpawnModel m = bedrockSpawnModel(false, d);
        EXPECT_EQ(m.innerRadius, 24);
        EXPECT(!m.legacySpawn);
        EXPECT(m.modernSimDistance());
        EXPECT_EQ(m.simDistance, d);
        if (d == 4) {
            EXPECT_EQ(m.outerRadius, 44);
            EXPECT_EQ(m.chunkTaxicabLimit, 0);
            EXPECT(!m.usesChunkTaxicab());
        } else {
            EXPECT_EQ(m.outerRadius, 128);
            EXPECT_EQ(m.chunkTaxicabLimit, d - 1);
            EXPECT(m.usesChunkTaxicab());
        }
    }
    // Clamping to 4..12.
    {
        BedrockSpawnModel lo = bedrockSpawnModel(false, 3);
        EXPECT_EQ(lo.simDistance, 4);
        EXPECT_EQ(lo.outerRadius, 44);
        EXPECT_EQ(lo.chunkTaxicabLimit, 0);
        BedrockSpawnModel hi = bedrockSpawnModel(false, 13);
        EXPECT_EQ(hi.simDistance, 12);
        EXPECT_EQ(hi.outerRadius, 128);
        EXPECT_EQ(hi.chunkTaxicabLimit, 11);
    }
    // Legacy (<1.18): fixed 24..54, simulation distance ignored geometrically.
    for (int d : {4, 8, 12}) {
        BedrockSpawnModel m = bedrockSpawnModel(true, d);
        EXPECT_EQ(m.innerRadius, 24);
        EXPECT_EQ(m.outerRadius, 54);
        EXPECT_EQ(m.chunkTaxicabLimit, 0);
        EXPECT(m.legacySpawn);
        EXPECT(!m.modernSimDistance());
        EXPECT(!m.usesChunkTaxicab());
        EXPECT_EQ(m.simDistance, d);
    }
    {
        BedrockSpawnModel lo = bedrockSpawnModel(true, 0);
        EXPECT_EQ(lo.simDistance, 4);
        EXPECT_EQ(lo.outerRadius, 54);
        BedrockSpawnModel hi = bedrockSpawnModel(true, 99);
        EXPECT_EQ(hi.simDistance, 12);
        EXPECT_EQ(hi.outerRadius, 54);
    }
    // Registry legacy flag maps exactly to <1.18 spawn model.
    for (const VersionInfo& v : allVersions()) {
        if (v.platform != Platform::Bedrock) continue;
        BedrockSpawnModel m = bedrockSpawnModel(v.legacySpawn, 8);
        if (v.legacySpawn) {
            EXPECT_EQ(m.outerRadius, 54);
            EXPECT_EQ(m.chunkTaxicabLimit, 0);
            EXPECT(m.legacySpawn);
        } else {
            EXPECT_EQ(m.outerRadius, 128);
            EXPECT_EQ(m.chunkTaxicabLimit, 7);
            EXPECT(!m.legacySpawn);
        }
    }
}

// ---------------------------------------------------------------------------
// Bedrock adapter vectors (structure positions, biome gates, version groups)
// ---------------------------------------------------------------------------
void testBedrockAdapterVectors() {
    EXPECT(bedrockRuntimeAvailable());
    auto mod = makeWorldGen(WorldGenSettings{12345, Platform::Bedrock, kBedrockModernId, 8});
    EXPECT(mod != nullptr);
    if (!mod) return;

    // Required known vector.
    const StructurePosition p = mod->structurePosition(-61, -31);
    EXPECT_EQ(p.x, -30984);
    EXPECT_EQ(p.z, -15752);
    EXPECT(mod->isViableSwampHut(p.x, p.z));
    EXPECT(mod->isViableSwampHut(-11256, -488));
    EXPECT(mod->isViableSwampHut(-504, -16248));
    EXPECT(!mod->isViableSwampHut(-11480, -4376));
    EXPECT(!mod->isViableSwampHut(104, 56));

    std::printf("Bedrock version-group gate vectors (seed 12345):\n");
    // Groups whose biome gate at (-30984,-15752) is swamp (1.18..26.60 groups,
    // ids 100..108): same origin and swamp gate. (1.16–1.17.41, id 109, also
    // uses the modern spawn model but has the older biome gate; see below.)
    for (int id = 100; id <= 108; ++id) {
        auto g = makeWorldGen(WorldGenSettings{12345, Platform::Bedrock, id, 8});
        EXPECT(g != nullptr);
        if (!g) continue;
        const StructurePosition q = g->structurePosition(-61, -31);
        EXPECT_EQ(q.x, -30984);
        EXPECT_EQ(q.z, -15752);
        EXPECT(g->isViableSwampHut(q.x, q.z));
        const int b = g->biomeAt(q.x, 63, q.z);
        EXPECT_EQ(b, 6);
        EXPECT(std::string(biomeName(b)) == "swamp");
        std::printf("  id=%d [%s] origin=(%d,%d) gate=1 biome=%s\n", id, findVersion(id)->label,
                    q.x, q.z, biomeName(b));
    }
    // Old-biome groups (1.16–1.17.41 and the legacy-spawn groups 1.14 and
    // older): identical origin, but (-30984,-15752) is not swamp there.
    for (int id = kBedrockGateFalseFirstId; id <= 116; ++id) {
        auto g = makeWorldGen(WorldGenSettings{12345, Platform::Bedrock, id, 8});
        EXPECT(g != nullptr);
        if (!g) continue;
        const StructurePosition q = g->structurePosition(-61, -31);
        EXPECT_EQ(q.x, -30984);
        EXPECT_EQ(q.z, -15752);
        EXPECT(!g->isViableSwampHut(q.x, q.z));
        const std::string name = biomeName(g->biomeAt(q.x, 63, q.z));
        if (id <= 112) EXPECT(name == "deep_lukewarm_ocean");
        else EXPECT(name == "deep_ocean");
        std::printf("  id=%d [%s] origin=(%d,%d) gate=0 biome=%s\n", id, findVersion(id)->label,
                    q.x, q.z, name.c_str());
    }

    // Version-group split: 1.18 only at region (-23,-9) -> (-11480,-4376).
    {
        const StructurePosition q = mod->structurePosition(-23, -9);
        EXPECT_EQ(q.x, -11480);
        EXPECT_EQ(q.z, -4376);
        auto g108 = makeWorldGen(WorldGenSettings{12345, Platform::Bedrock, 108, 8});
        auto g107 = makeWorldGen(WorldGenSettings{12345, Platform::Bedrock, 107, 8});
        auto g109 = makeWorldGen(WorldGenSettings{12345, Platform::Bedrock, kBedrockLegacyId, 8});
        EXPECT(g108 && g107 && g109);
        if (g108 && g107 && g109) {
            EXPECT(g108->isViableSwampHut(q.x, q.z));
            EXPECT(!g107->isViableSwampHut(q.x, q.z));
            EXPECT(!g109->isViableSwampHut(q.x, q.z));
            EXPECT(std::string(biomeName(g108->biomeAt(q.x, 63, q.z))) == "swamp");
            EXPECT(std::string(biomeName(g107->biomeAt(q.x, 63, q.z))) == "savanna");
            EXPECT(std::string(biomeName(g109->biomeAt(q.x, 63, q.z))) == "forest");
        }
    }
    // Region (0,0): origin same for all Bedrock groups; never swamp.
    // Biome sample itself differs by era (modern 1.21.60 ocean, legacy 1.16 river).
    {
        auto g104 = makeWorldGen(WorldGenSettings{12345, Platform::Bedrock, kBedrockModernId, 8});
        auto g109 = makeWorldGen(WorldGenSettings{12345, Platform::Bedrock, kBedrockLegacyId, 8});
        EXPECT(g104 && g109);
        for (auto* g : {g104.get(), g109.get()}) {
            if (!g) continue;
            const StructurePosition q = g->structurePosition(0, 0);
            EXPECT_EQ(q.x, 104);
            EXPECT_EQ(q.z, 56);
            EXPECT(!g->isViableSwampHut(q.x, q.z));
        }
        if (g104 && g109) {
            EXPECT(std::string(biomeName(g104->biomeAt(104, 63, 56))) == "ocean");
            EXPECT(std::string(biomeName(g109->biomeAt(104, 63, 56))) == "river");
        }
    }
}

// ---------------------------------------------------------------------------
// Bedrock window scans: total huts + first-hit regressions for five seeds
// ---------------------------------------------------------------------------
void testBedrockWindowVectors() {
    struct Vec {
        long long seed;
        int count;
        int scanX, scanZ;   // first viable origin in (rz asc, rx asc) scan order
        int byX, byZ;       // lexicographically first origin by (x, z)
    };
    // Window rx -80..79, rz -40..39 (12,800 regions), version 1.21.60–26.10.
    const Vec vecs[] = {
        {12345, 84, 37912, -20136, -40808, 11960},
        {0, 149, 22264, -20296, -40200, 8312},
        {1, 111, -1288, -20456, -38632, 7544},
        {42, 133, 17032, -20120, -40888, 17512},
        {987654321, 172, -4456, -20168, -40696, -7320},
    };
    auto g = makeWorldGen(WorldGenSettings{1, Platform::Bedrock, kBedrockModernId, 8});
    EXPECT(g != nullptr);
    if (!g) return;
    for (const Vec& v : vecs) {
        auto wg = makeWorldGen(WorldGenSettings{v.seed, Platform::Bedrock, kBedrockModernId, 8});
        EXPECT(wg != nullptr);
        if (!wg) continue;
        std::vector<BedrockHut> huts;
        for (int rz = -40; rz <= 39; ++rz) {
            for (int rx = -80; rx <= 79; ++rx) {
                const StructurePosition p = wg->structurePosition(rx, rz);
                if (p.x == 0 && p.z == 0) continue;
                if (wg->isViableSwampHut(p.x, p.z)) huts.push_back(BedrockHut{p.x, p.z});
            }
        }
        std::printf("Bedrock window seed=%lld: huts=%zu (expect %d), scan-first=(%d,%d)\n", v.seed,
                    huts.size(), v.count, v.scanX, v.scanZ);
        EXPECT_EQ(huts.size(), v.count);
        if (!huts.empty()) {
            EXPECT_EQ(huts.front().x, v.scanX);
            EXPECT_EQ(huts.front().z, v.scanZ);
        }
        BedrockHut minHut{0, 0};
        bool haveMin = false;
        for (const BedrockHut& h : huts) {
            if (!haveMin || h.x < minHut.x || (h.x == minHut.x && h.z < minHut.z)) {
                minHut = h;
                haveMin = true;
            }
        }
        if (haveMin) {
            EXPECT_EQ(minHut.x, v.byX);
            EXPECT_EQ(minHut.z, v.byZ);
        }
    }
    // Small centred square: 4,225 regions (centre 0, radius 16,384 blocks) for
    // seed 12345 has 25 swamp huts in the 1.21.60–26.10 group.
    {
        const SearchOutcome o = bedrockSearch(12345, kBedrockModernId, 0, 0, 16384, 8, 4);
        EXPECT(o.error == SearchError::None);
        EXPECT(o.progress.completed);
        EXPECT_EQ(o.progress.totalRegions, 4225);
        EXPECT_EQ(o.progress.hits, 25);
        EXPECT_EQ(o.coverage.totalHuts, 25);
        EXPECT_EQ(o.coverage.count, 1);
        EXPECT(o.coverage.valid);
        EXPECT_EQ(o.coverage.huts.size(), 1);
    }
}

// ---------------------------------------------------------------------------
// Coverage solver: boundary semantics, duplicates, tie-break, cancellation
// ---------------------------------------------------------------------------
void testBedrockCoverageSolver() {
    const BedrockSpawnModel d8 = bedrockSpawnModel(false, 8);
    const BedrockSpawnModel d4 = bedrockSpawnModel(false, 4);
    const BedrockSpawnModel legacy = bedrockSpawnModel(true, 8);
    const std::vector<BedrockHut> one = {{0, 0}};

    auto cov = [](const std::vector<BedrockHut>& hs, BlockBounds b, const BedrockSpawnModel& m) {
        return findBestBedrockCoverage(hs, b, m, nullptr);
    };

    // ---- empty / no-cover cases -------------------------------------------
    {
        const BedrockCoverage c = cov({}, BlockBounds{-10, 10, -10, 10}, d8);
        EXPECT(!c.valid);
        EXPECT_EQ(c.count, 0);
        EXPECT_EQ(c.totalHuts, 0);
        EXPECT(c.huts.empty());
        EXPECT_EQ(c.centerX, -10);
        EXPECT_EQ(c.centerZ, -10);
    }
    {
        const BedrockCoverage c = cov(one, BlockBounds{0, 0, 0, 0}, d8);
        EXPECT(!c.valid);
        EXPECT_EQ(c.count, 0);
        EXPECT_EQ(c.totalHuts, 1);
        EXPECT(c.huts.empty());
        EXPECT_EQ(c.centerX, 0);
        EXPECT_EQ(c.centerZ, 0);
    }
    {
        // Far-away square: nearest center (200,200) is ~283 blocks from the
        // hut, well outside the 128 shell, so no plan is possible.
        const BedrockCoverage c = cov(one, BlockBounds{200, 250, 200, 250}, d8);
        EXPECT(!c.valid);
        EXPECT_EQ(c.count, 0);
        EXPECT_EQ(c.totalHuts, 1);
        EXPECT_EQ(c.centerX, 200);
        EXPECT_EQ(c.centerZ, 200);
    }

    // ---- single-hut exact boundaries, modern D=8: 24..128 + chunk diff <= 7 -
    // Bounds restricted to one candidate center makes the expected optimum
    // unambiguous. Negative chunk boundaries exercise floor division.
    struct OneCase {
        const char* name;
        BlockBounds b;
        const BedrockSpawnModel* m;
        bool valid;
        int cx, cz;
    };
    {
        const OneCase cases[] = {
            {"D8 d=24 included", {24, 24, 0, 0}, &d8, true, 24, 0},
            {"D8 d=23 excluded", {23, 23, 0, 0}, &d8, false, 23, 0},
            {"D8 x=112 boundary valid", {112, 112, 0, 0}, &d8, true, 112, 0},
            {"D8 x=128 chunk diff 8 invalid", {128, 128, 0, 0}, &d8, false, 128, 0},
            {"D8 x=-112 boundary valid", {-112, -112, 0, 0}, &d8, true, -112, 0},
            {"D8 x=-111 valid", {-111, -111, 0, 0}, &d8, true, -111, 0},
            {"D8 x=-128 chunk diff 8 invalid", {-128, -128, 0, 0}, &d8, false, -128, 0},
            {"D8 z=-112 boundary valid", {0, 0, -112, -112}, &d8, true, 0, -112},
            {"D8 z=-128 invalid", {0, 0, -128, -128}, &d8, false, 0, -128},
            {"D8 x=-112 z=15 valid", {-112, -112, 15, 15}, &d8, true, -112, 15},
            {"D8 x=-112 z=-1 invalid (taxicab)", {-112, -112, -1, -1}, &d8, false, -112, -1},
            {"D4 d=24 included", {24, 24, 0, 0}, &d4, true, 24, 0},
            {"D4 d=44 included", {44, 44, 0, 0}, &d4, true, 44, 0},
            {"D4 d=45 excluded", {45, 45, 0, 0}, &d4, false, 45, 0},
            {"legacy d=24 included", {24, 24, 0, 0}, &legacy, true, 24, 0},
            {"legacy d=54 included", {-54, -54, 0, 0}, &legacy, true, -54, 0},
            {"legacy d=55 excluded", {-55, -55, 0, 0}, &legacy, false, -55, 0},
            {"legacy d=23 excluded", {-23, -23, 0, 0}, &legacy, false, -23, 0},
        };
        int boundaryCases = 0;
        for (const OneCase& c : cases) {
            const BedrockCoverage r = cov(one, c.b, *c.m);
            if (r.valid != c.valid || r.centerX != c.cx || r.centerZ != c.cz) {
                std::fprintf(stderr,
                             "FAIL coverage boundary '%s': got valid=%d center=(%d,%d), expected valid=%d center=(%d,%d)\n",
                             c.name, r.valid ? 1 : 0, r.centerX, r.centerZ, c.valid ? 1 : 0, c.cx,
                             c.cz);
            }
            ++g_checks;
            EXPECT_EQ(r.valid ? 1 : 0, c.valid ? 1 : 0);
            EXPECT_EQ(r.centerX, c.cx);
            EXPECT_EQ(r.centerZ, c.cz);
            EXPECT_EQ(r.count, c.valid ? 1 : 0);
            EXPECT_EQ(r.huts.size(), static_cast<std::size_t>(c.valid ? 1 : 0));
            EXPECT_EQ(r.totalHuts, 1);
            ++boundaryCases;
        }
        std::printf("coverage single-hut boundary cases: %d checked\n", boundaryCases);
    }

    // Lexicographically smallest feasible center for a single hut (header
    // tie-break): wide bounds [-200..200]^2.
    {
        const BlockBounds wide{-200, 200, -200, 200};
        const BedrockCoverage d8c = cov(one, wide, d8);
        EXPECT(d8c.valid);
        EXPECT_EQ(d8c.count, 1);
        EXPECT_EQ(d8c.centerX, -112);
        EXPECT_EQ(d8c.centerZ, 0);
        const BedrockCoverage d4c = cov(one, wide, d4);
        EXPECT(d4c.valid);
        EXPECT_EQ(d4c.centerX, -44);
        EXPECT_EQ(d4c.centerZ, 0);
        const BedrockCoverage lc = cov(one, wide, legacy);
        EXPECT(lc.valid);
        EXPECT_EQ(lc.centerX, -54);
        EXPECT_EQ(lc.centerZ, 0);
    }

    // ---- duplicates collapse; totalHuts keeps the input count ------------
    {
        const std::vector<BedrockHut> dup = {{0, 0}, {0, 0}};
        const BedrockCoverage c = cov(dup, BlockBounds{-100, 100, -100, 100}, d8);
        EXPECT(c.valid);
        EXPECT_EQ(c.totalHuts, 2);
        EXPECT_EQ(c.count, 1);
        EXPECT_EQ(c.huts.size(), 1);
        EXPECT_EQ(c.huts[0].x, 0);
        EXPECT_EQ(c.huts[0].z, 0);
        EXPECT(c.centerX >= -100 && c.centerX <= 100 && c.centerZ >= -100 && c.centerZ <= 100);
    }

    // ---- two-hut cluster: maximum is 2, coverage is subset of valid huts --
    {
        const std::vector<BedrockHut> two = {{0, 0}, {30, 0}};
        const BlockBounds wide{-200, 200, -200, 200};
        for (const BedrockSpawnModel* m : {&d8, &d4, &legacy}) {
            const BedrockCoverage c = cov(two, wide, *m);
            EXPECT(c.valid);
            EXPECT_EQ(c.totalHuts, 2);
            EXPECT_EQ(c.count, 2);
            EXPECT_EQ(c.huts.size(), 2);
            if (c.huts.size() == 2) {
                EXPECT_EQ(c.huts[0].x, 0);
                EXPECT_EQ(c.huts[0].z, 0);
                EXPECT_EQ(c.huts[1].x, 30);
                EXPECT_EQ(c.huts[1].z, 0);
            }
            // Validate every covered hut against the model.
            for (const BedrockHut& h : c.huts) {
                const long long dx = (long long)h.x - c.centerX;
                const long long dz = (long long)h.z - c.centerZ;
                const long long d2 = dx * dx + dz * dz;
                EXPECT(d2 >= (long long)m->innerRadius * m->innerRadius);
                EXPECT(d2 <= (long long)m->outerRadius * m->outerRadius);
                if (m->chunkTaxicabLimit > 0) {
                    const int tax = std::abs(floorDiv(h.x, 16) - floorDiv(c.centerX, 16)) +
                                    std::abs(floorDiv(h.z, 16) - floorDiv(c.centerZ, 16));
                    EXPECT(tax <= m->chunkTaxicabLimit);
                }
            }
            EXPECT(c.centerX >= -200 && c.centerX <= 200 && c.centerZ >= -200 &&
                   c.centerZ <= 200);
        }
        // Reversed input must give the same plan (input-order independence).
        const std::vector<BedrockHut> rev = {{30, 0}, {0, 0}};
        const BedrockCoverage a = cov(two, wide, d8);
        const BedrockCoverage b = cov(rev, wide, d8);
        EXPECT_EQ(a.count, b.count);
        EXPECT_EQ(a.centerX, b.centerX);
        EXPECT_EQ(a.centerZ, b.centerZ);
        EXPECT(sameHuts(a.huts, b.huts));
        // Covered origins must be sorted by (x, z).
        for (std::size_t i = 1; i < a.huts.size(); ++i) {
            EXPECT(a.huts[i - 1].x < a.huts[i].x ||
                   (a.huts[i - 1].x == a.huts[i].x && a.huts[i - 1].z < a.huts[i].z));
        }
        // Heuristic-only path (exact scan disabled) still finds both.
        BedrockCoverageOptions opt;
        opt.allowExactScan = false;
        opt.exactScanWorkBudget = 0;
        const BedrockCoverage h = findBestBedrockCoverage(two, wide, d8, nullptr, opt);
        EXPECT(h.valid);
        EXPECT_EQ(h.count, 2);
        EXPECT_EQ(h.huts.size(), 2);
    }

    // ---- pre-cancelled solver returns promptly with cancel flag -----------
    {
        std::vector<BedrockHut> many;
        for (int i = 0; i < 20; ++i) many.push_back(BedrockHut{i * 24, 0});
        std::atomic<bool> cancel{true};
        bool wasCancelled = false;
        BedrockCoverageOptions opt;
        opt.cancelled = &wasCancelled;
        const BedrockCoverage c =
            findBestBedrockCoverage(many, BlockBounds{-100, 1000, -1000, 1000}, d8, &cancel, opt);
        EXPECT(wasCancelled);
        EXPECT_EQ(c.totalHuts, 20);
        EXPECT(c.count == static_cast<int>(c.huts.size()));
    }
}

// ---------------------------------------------------------------------------
// Bedrock search pipeline: coverage, versions, simulation distance, threads
// ---------------------------------------------------------------------------
void testBedrockSearchPipeline() {
    // The required vector around (-30984,-15752), 1.21.60–26.10 / D=8.
    {
        const SearchOutcome o = bedrockSearch(12345, kBedrockModernId, -30984, -15752, 100, 8, 1);
        EXPECT(o.error == SearchError::None);
        EXPECT(o.progress.completed);
        EXPECT_EQ(o.progress.totalRegions, 1);
        EXPECT_EQ(o.progress.processedRegions, 1);
        EXPECT_EQ(o.progress.hits, 1);
        EXPECT(o.progress.coveragePhase);
        EXPECT(o.hits.empty());  // Java hits are not used for Bedrock
        EXPECT_EQ(o.coverage.totalHuts, 1);
        EXPECT(o.coverage.valid);
        EXPECT_EQ(o.coverage.count, 1);
        EXPECT_EQ(o.coverage.huts.size(), 1);
        EXPECT_EQ(o.coverage.outerRadius, 128);
        EXPECT_EQ(o.coverage.innerRadius, 24);
        EXPECT_EQ(o.coverage.chunkTaxicabLimit, 7);
        EXPECT_EQ(o.coverage.simDistance, 8);
        EXPECT(!o.coverage.legacySpawn);
        if (!o.coverage.huts.empty()) {
            EXPECT_EQ(o.coverage.huts[0].x, -30984);
            EXPECT_EQ(o.coverage.huts[0].z, -15752);
        }
        const long long dx = (long long)o.coverage.centerX + 30984;
        const long long dz = (long long)o.coverage.centerZ + 15752;
        const long long d2 = dx * dx + dz * dz;
        EXPECT(d2 >= 24LL * 24 && d2 <= 128LL * 128);
        EXPECT(o.coverage.centerX >= -31084 && o.coverage.centerX <= -30884);
        EXPECT(o.coverage.centerZ >= -15852 && o.coverage.centerZ <= -15652);
        const int tax = std::abs(floorDiv(-30984, 16) - floorDiv(o.coverage.centerX, 16)) +
                        std::abs(floorDiv(-15752, 16) - floorDiv(o.coverage.centerZ, 16));
        EXPECT(tax <= 7);
        std::printf("Bedrock coverage centre=%d,%d dist2=%lld chunkdiff=%d count=%d\n",
                    o.coverage.centerX, o.coverage.centerZ, d2, tax, o.coverage.count);
    }
    // D=4: shell 24..44, no chunk constraint.
    {
        const SearchOutcome o = bedrockSearch(12345, kBedrockModernId, -30984, -15752, 100, 4, 1);
        EXPECT(o.error == SearchError::None);
        EXPECT(o.progress.completed);
        EXPECT_EQ(o.coverage.outerRadius, 44);
        EXPECT_EQ(o.coverage.chunkTaxicabLimit, 0);
        EXPECT_EQ(o.coverage.simDistance, 4);
        EXPECT(o.coverage.valid);
        EXPECT_EQ(o.coverage.count, 1);
        const long long dx = (long long)o.coverage.centerX + 30984;
        const long long dz = (long long)o.coverage.centerZ + 15752;
        EXPECT(dx * dx + dz * dz >= 24LL * 24 && dx * dx + dz * dz <= 44LL * 44);
    }
    // Legacy version group: same candidate origin, but gate fails -> no huts.
    {
        const SearchOutcome o =
            bedrockSearch(12345, kBedrockLegacyId, -30984, -15752, 100, 12, 1);
        EXPECT(o.error == SearchError::None);
        EXPECT(o.progress.completed);
        EXPECT_EQ(o.progress.totalRegions, 1);
        EXPECT_EQ(o.progress.hits, 0);
        EXPECT_EQ(o.coverage.totalHuts, 0);
        EXPECT(!o.coverage.valid);
        EXPECT_EQ(o.coverage.count, 0);
        EXPECT(o.hits.empty());
    }
    // Candidate origin exactly at the centre with r=0: the single swamp hut is
    // found (totalHuts=1) but no center can cover it because d=0 < 24.
    {
        const SearchOutcome o = bedrockSearch(12345, kBedrockModernId, -30984, -15752, 0, 8, 1);
        EXPECT(o.error == SearchError::None);
        EXPECT(o.progress.completed);
        EXPECT_EQ(o.progress.totalRegions, 1);
        EXPECT_EQ(o.progress.hits, 1);
        EXPECT_EQ(o.coverage.totalHuts, 1);
        EXPECT(!o.coverage.valid);
        EXPECT_EQ(o.coverage.count, 0);
    }
    // No-hut region: totalHuts=0, invalid coverage, still a clean completion.
    {
        ProgressLog log;
        SearchConfig cfg = defaultSearchConfig();
        cfg.seed = 12345;
        cfg.platform = Platform::Bedrock;
        cfg.versionId = kBedrockModernId;
        cfg.centerX = 0;
        cfg.centerZ = 0;
        cfg.radius = 0;
        cfg.threads = 1;
        const SearchOutcome o = runSearch(cfg, nullptr, [&log](const SearchProgress& p) { log.add(p); });
        EXPECT(o.error == SearchError::None);
        EXPECT(o.progress.completed);
        EXPECT(o.progress.coveragePhase);
        EXPECT_EQ(o.progress.totalRegions, 1);
        EXPECT_EQ(o.progress.processedRegions, 1);
        EXPECT_EQ(o.progress.hits, 0);
        EXPECT_EQ(o.coverage.totalHuts, 0);
        EXPECT(!o.coverage.valid);
        EXPECT(o.coverage.huts.empty());
        const std::vector<SearchProgress> ev = log.snapshot();
        EXPECT(!ev.empty());
        if (!ev.empty()) {
            EXPECT(ev.back().completed);
            EXPECT(ev.back().coveragePhase);
            EXPECT_EQ(ev.back().hits, 0);
        }
    }
    // Version difference inside one square (centre 0, r=16384):
    // 1.21.60–26.10 has 25 huts; 1.18 has 33 (its own biome gate).
    {
        const SearchOutcome m104 = bedrockSearch(12345, 104, 0, 0, 16384, 8, 4);
        const SearchOutcome m108 = bedrockSearch(12345, 108, 0, 0, 16384, 8, 4);
        const SearchOutcome m107 = bedrockSearch(12345, 107, 0, 0, 16384, 8, 4);
        EXPECT(m104.error == SearchError::None && m108.error == SearchError::None &&
               m107.error == SearchError::None);
        EXPECT_EQ(m104.coverage.totalHuts, 25);
        EXPECT_EQ(m108.coverage.totalHuts, 33);
        EXPECT_EQ(m107.coverage.totalHuts, 25);
        EXPECT_EQ(m104.progress.hits, 25);
        EXPECT_EQ(m108.progress.hits, 33);
        EXPECT(m104.coverage.valid && m108.coverage.valid && m107.coverage.valid);
    }
    // Thread consistency for the Bedrock pipeline (deterministic result order).
    {
        SearchOutcome r1 = bedrockSearch(12345, kBedrockModernId, 0, 0, 16384, 8, 1);
        SearchOutcome r4 = bedrockSearch(12345, kBedrockModernId, 0, 0, 16384, 8, 4);
        SearchOutcome r12 = bedrockSearch(12345, kBedrockModernId, 0, 0, 16384, 8, 12);
        for (const SearchOutcome* r : {&r4, &r12}) {
            EXPECT(r->error == SearchError::None);
            EXPECT(r->progress.completed);
            EXPECT_EQ(r->coverage.totalHuts, r1.coverage.totalHuts);
            EXPECT_EQ(r->coverage.count, r1.coverage.count);
            EXPECT_EQ(r->coverage.centerX, r1.coverage.centerX);
            EXPECT_EQ(r->coverage.centerZ, r1.coverage.centerZ);
            EXPECT(sameHuts(r->coverage.huts, r1.coverage.huts));
        }
    }
    // Simulation distance changes the shell/chunk constraint and coverage.
    {
        const SearchOutcome s4 = bedrockSearch(12345, kBedrockModernId, 0, 0, 16384, 4, 4);
        const SearchOutcome s8 = bedrockSearch(12345, kBedrockModernId, 0, 0, 16384, 8, 4);
        const SearchOutcome s12 = bedrockSearch(12345, kBedrockModernId, 0, 0, 16384, 12, 4);
        EXPECT(s4.coverage.valid && s8.coverage.valid && s12.coverage.valid);
        EXPECT_EQ(s4.coverage.outerRadius, 44);
        EXPECT_EQ(s4.coverage.chunkTaxicabLimit, 0);
        EXPECT_EQ(s8.coverage.outerRadius, 128);
        EXPECT_EQ(s8.coverage.chunkTaxicabLimit, 7);
        EXPECT_EQ(s12.coverage.outerRadius, 128);
        EXPECT_EQ(s12.coverage.chunkTaxicabLimit, 11);
        EXPECT_EQ(s4.coverage.simDistance, 4);
        EXPECT_EQ(s8.coverage.simDistance, 8);
        EXPECT_EQ(s12.coverage.simDistance, 12);
        EXPECT(s12.coverage.count >= s8.coverage.count);
        EXPECT(s8.coverage.count >= s4.coverage.count);
        // Validate every covered hut against the corresponding model.
        auto validate = [](const SearchOutcome& o, const BedrockSpawnModel& m) {
            for (const BedrockHut& h : o.coverage.huts) {
                const long long dx = (long long)h.x - o.coverage.centerX;
                const long long dz = (long long)h.z - o.coverage.centerZ;
                const long long d2 = dx * dx + dz * dz;
                if (d2 < (long long)m.innerRadius * m.innerRadius ||
                    d2 > (long long)m.outerRadius * m.outerRadius)
                    return false;
                if (m.chunkTaxicabLimit > 0) {
                    const int tax = std::abs(floorDiv(h.x, 16) - floorDiv(o.coverage.centerX, 16)) +
                                    std::abs(floorDiv(h.z, 16) - floorDiv(o.coverage.centerZ, 16));
                    if (tax > m.chunkTaxicabLimit) return false;
                }
            }
            return true;
        };
        EXPECT(validate(s4, bedrockSpawnModel(false, 4)));
        EXPECT(validate(s8, bedrockSpawnModel(false, 8)));
        EXPECT(validate(s12, bedrockSpawnModel(false, 12)));
    }
    // A square small enough to contain two coverable huts: seed 1, centre 0,
    // r=8192 has 14 swamp huts; the solver covers at least 2 of them.
    {
        const SearchOutcome o = bedrockSearch(1, kBedrockModernId, 0, 0, 8192, 8, 4);
        EXPECT(o.error == SearchError::None);
        EXPECT(o.progress.completed);
        EXPECT_EQ(o.progress.totalRegions, 1089);
        EXPECT_EQ(o.coverage.totalHuts, 14);
        EXPECT(o.coverage.valid);
        EXPECT(o.coverage.count >= 2);
        EXPECT_EQ(o.coverage.huts.size(), static_cast<std::size_t>(o.coverage.count));
        EXPECT(o.coverage.count <= o.coverage.totalHuts);
    }

    // ---- invalid Bedrock search configurations ----------------------------
    {
        SearchConfig c = defaultSearchConfig();
        c.seed = 12345;
        c.platform = Platform::Bedrock;
        c.versionId = kBedrockModernId;
        c.radius = kBedrockMaxRadius + 1;
        const SearchOutcome o = runSearch(c);
        EXPECT(o.error == SearchError::InvalidConfiguration);
        EXPECT_EQ(o.progress.totalRegions, 0);
        EXPECT_EQ(o.progress.processedRegions, 0);
        EXPECT(o.hits.empty());
        EXPECT(!o.coverage.valid);
    }
    {
        SearchConfig c = defaultSearchConfig();
        c.seed = 12345;
        c.platform = Platform::Bedrock;
        c.versionId = 999;  // unknown
        const SearchOutcome o = runSearch(c);
        EXPECT(o.error == SearchError::InvalidConfiguration);
        EXPECT(o.hits.empty());
        EXPECT(!o.coverage.valid);
        c.versionId = 0;  // Java group with Bedrock platform
        const SearchOutcome o2 = runSearch(c);
        EXPECT(o2.error == SearchError::InvalidConfiguration);
    }

    // ---- Bedrock cancellation ---------------------------------------------
    {
        SearchConfig c = defaultSearchConfig();
        c.seed = 12345;
        c.platform = Platform::Bedrock;
        c.versionId = kBedrockModernId;
        c.centerX = 0;
        c.centerZ = 0;
        c.radius = 262144;  // 1,050,625 regions: long enough to cancel mid-scan
        c.threads = 4;
        std::atomic<bool> cancel{false};
        std::thread t([&] {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            cancel.store(true);
        });
        const SearchOutcome o = runSearch(c, &cancel);
        t.join();
        std::printf("Bedrock cancel: processed=%lld/%lld hits=%d cancelled=%d cov.valid=%d\n",
                    (long long)o.progress.processedRegions, (long long)o.progress.totalRegions,
                    o.progress.hits, o.cancelled ? 1 : 0, o.coverage.valid ? 1 : 0);
        EXPECT(o.error == SearchError::None);
        EXPECT(o.cancelled);
        EXPECT(o.progress.cancelled);
        EXPECT(!o.progress.completed);
        EXPECT(o.progress.processedRegions < o.progress.totalRegions);
        EXPECT(!o.coverage.valid);
    }
    {
        const SearchOutcome o = [&] {
            SearchConfig c = defaultSearchConfig();
            c.seed = 12345;
            c.platform = Platform::Bedrock;
            c.versionId = kBedrockModernId;
            c.centerX = 0;
            c.centerZ = 0;
            c.radius = 16384;
            c.threads = 1;
            std::atomic<bool> cancel{true};
            return runSearch(c, &cancel);
        }();
        EXPECT(o.error == SearchError::None);
        EXPECT(o.cancelled);
        EXPECT_EQ(o.progress.processedRegions, 0);
        EXPECT_EQ(o.progress.totalRegions, 4225);
        EXPECT(!o.progress.completed);
        EXPECT_EQ(o.progress.hits, 0);
        EXPECT(!o.coverage.valid);
    }
}

// ---------------------------------------------------------------------------
// Biome palette + biome-grid basics
// ---------------------------------------------------------------------------
void testBiomePaletteAndGrid() {
    EXPECT_EQ(biomeColor(6), 0x4B6B3Au);
    EXPECT(std::string(biomeName(6)) == "swamp");
    EXPECT_EQ(biomeColor(0), 0x3D6FBEu);
    EXPECT(std::string(biomeName(0)) == "ocean");
    EXPECT_EQ(biomeColor(1), 0x8DB360u);
    EXPECT(std::string(biomeName(1)) == "plains");
    EXPECT_EQ(biomeColor(-1), 0x2A2A2Au);
    EXPECT(std::string(biomeName(-1)) == "unknown");
    EXPECT(std::string(biomeName(9999)) == "unknown");
    const std::uint32_t unk1 = biomeColor(9999);
    const std::uint32_t unk2 = biomeColor(9999);
    EXPECT(unk1 == unk2);
    EXPECT(unk1 != 0u);
    EXPECT(unk1 != biomeColor(6));

    const WorldGenSettings js{kKnownSeed, Platform::Java, kJavaDefaultId, 8};
    const BiomeGrid g = sampleBiomeGrid(js, 13000, -4000, 17000, 0, 20, 12);
    EXPECT(g.ok);
    EXPECT(g.error.empty());
    EXPECT_EQ(g.x0, 13000);
    EXPECT_EQ(g.x1, 17000);
    EXPECT_EQ(g.z0, -4000);
    EXPECT_EQ(g.z1, 0);
    EXPECT_EQ(g.cols, 20);
    EXPECT_EQ(g.rows, 12);
    EXPECT_EQ(g.sampleY, 63);
    EXPECT_EQ(g.colors.size(), 240);
    EXPECT(!g.legend.empty());
    EXPECT(g.legend.size() <= 8);
    for (std::size_t i = 0; i < g.legend.size(); ++i) {
        EXPECT(!g.legend[i].name.empty());
        EXPECT(g.legend[i].rgb == biomeColor(g.legend[i].id));
        EXPECT(g.legend[i].cells > 0);
        EXPECT(g.legend[i].id != -1);
        if (i > 0) EXPECT(g.legend[i - 1].cells >= g.legend[i].cells);
    }
    int nonzero = 0;
    for (std::uint32_t c : g.colors) {
        if (c != 0u) ++nonzero;
    }
    EXPECT_EQ(nonzero, 240);
    const BiomeGrid g2 = sampleBiomeGrid(js, 13000, -4000, 17000, 0, 20, 12);
    EXPECT(g2.ok);
    EXPECT(g2.colors == g.colors);

    // Bedrock grid uses its own biome data and differs from the Java grid.
    const WorldGenSettings bs{12345, Platform::Bedrock, kBedrockModernId, 8};
    const BiomeGrid gb = sampleBiomeGrid(bs, 13000, -4000, 17000, 0, 20, 12);
    EXPECT(gb.ok);
    EXPECT(gb.error.empty());
    EXPECT_EQ(gb.colors.size(), 240);
    EXPECT_EQ(gb.sampleY, 63);
    EXPECT(!gb.legend.empty());
    EXPECT(gb.legend.size() <= 8);
    EXPECT(gb.colors != g.colors);
    for (const BiomeLegendEntry& e : gb.legend) {
        EXPECT(!e.name.empty());
        EXPECT(e.rgb == biomeColor(e.id));
    }

    // Invalid grids are rejected with a message, never silently sampled.
    {
        const BiomeGrid b1 = sampleBiomeGrid(js, 1, 1, 0, 0, 2, 2);
        EXPECT(!b1.ok);
        EXPECT(!b1.error.empty());
        EXPECT(b1.colors.empty());
        const BiomeGrid b2 = sampleBiomeGrid(js, 0, 0, 10, 10, 0, 2);
        EXPECT(!b2.ok);
        EXPECT(!b2.error.empty());
        const BiomeGrid b3 = sampleBiomeGrid(js, 0, 0, 10, 10, 257, 2);
        EXPECT(!b3.ok);
        const BiomeGrid b4 = sampleBiomeGrid(js, -30000001, 0, 0, 10, 2, 2);
        EXPECT(!b4.ok);
        EXPECT(!b4.error.empty());
        const BiomeGrid b5 = sampleBiomeGrid(js, 0, 0, 10, 10, 2, 0);
        EXPECT(!b5.ok);
        const WorldGenSettings badWs{1, Platform::Java, 9999, 8};
        const BiomeGrid b6 = sampleBiomeGrid(badWs, 0, 0, 10, 10, 2, 2);
        EXPECT(!b6.ok);
        EXPECT(!b6.error.empty());
    }
}

// ---------------------------------------------------------------------------
// B-001a: world types (default / large biomes / single swamp) for the biome map
// ---------------------------------------------------------------------------
void testWorldGenTypes() {
    EXPECT_EQ(static_cast<int>(WorldGenType::Default), 0);
    EXPECT_EQ(static_cast<int>(WorldGenType::LargeBiomes), 1);
    EXPECT_EQ(static_cast<int>(WorldGenType::SingleSwamp), 2);
    EXPECT_EQ(kSwampBiomeId, 6);
    EXPECT(worldGenTypeFromInt(0) == WorldGenType::Default);
    EXPECT(worldGenTypeFromInt(1) == WorldGenType::LargeBiomes);
    EXPECT(worldGenTypeFromInt(2) == WorldGenType::SingleSwamp);
    EXPECT(worldGenTypeFromInt(-1) == WorldGenType::Default);
    EXPECT(worldGenTypeFromInt(99) == WorldGenType::Default);
    {
        const WorldGenSettings ws;
        EXPECT(ws.worldType == WorldGenType::Default);
    }

    const int x0 = 13000, z0 = -4000, x1 = 17000, z1 = 0, cols = 20, rows = 12;
    WorldGenSettings def{kKnownSeed, Platform::Java, kJavaDefaultId, 8};
    EXPECT(def.worldType == WorldGenType::Default);
    const BiomeGrid gDef = sampleBiomeGrid(def, x0, z0, x1, z1, cols, rows);
    EXPECT(gDef.ok);
    EXPECT_EQ(gDef.colors.size(), 240);

    // Default world type is untouched by B-001a: an explicit Default setting
    // must reproduce the implicit (zero-initialised) sampling exactly.
    WorldGenSettings explicitDefault = def;
    explicitDefault.worldType = WorldGenType::Default;
    const BiomeGrid gDefExplicit = sampleBiomeGrid(explicitDefault, x0, z0, x1, z1, cols, rows);
    EXPECT(gDefExplicit.ok);
    EXPECT(gDefExplicit.colors == gDef.colors);

    // Large biomes: cubiomes LARGE_BIOMES changes the climate/biome layout, so
    // the same seed/range must produce at least one different biome cell.
    WorldGenSettings large = def;
    large.worldType = WorldGenType::LargeBiomes;
    const BiomeGrid gLarge = sampleBiomeGrid(large, x0, z0, x1, z1, cols, rows);
    EXPECT(gLarge.ok);
    EXPECT_EQ(gLarge.colors.size(), 240);
    int diffCells = 0;
    int firstDiff = -1;
    for (std::size_t i = 0; i < gLarge.colors.size(); ++i) {
        if (gLarge.colors[i] != gDef.colors[i]) {
            if (firstDiff < 0) firstDiff = static_cast<int>(i);
            ++diffCells;
        }
    }
    EXPECT(diffCells > 0);
    if (firstDiff >= 0) {
        std::printf("world types: large biomes differs from default in %d/240 cells "
                    "(first cell %d: default=0x%06X large=0x%06X)\n",
                    diffCells, firstDiff, gDef.colors[firstDiff], gLarge.colors[firstDiff]);
    }

    // Single biome (swamp, id 6): every sampled cell is swamp; legend is swamp.
    WorldGenSettings single = def;
    single.worldType = WorldGenType::SingleSwamp;
    const BiomeGrid gSingle = sampleBiomeGrid(single, x0, z0, x1, z1, cols, rows);
    EXPECT(gSingle.ok);
    EXPECT_EQ(gSingle.colors.size(), 240);
    for (std::uint32_t color : gSingle.colors) EXPECT(color == biomeColor(6));
    EXPECT_EQ(gSingle.legendAll.size(), 1);
    EXPECT_EQ(gSingle.legend.size(), 1);
    if (!gSingle.legendAll.empty()) {
        EXPECT_EQ(gSingle.legendAll[0].id, 6);
        EXPECT(std::string(gSingle.legendAll[0].name) == "swamp");
        EXPECT_EQ(gSingle.legendAll[0].cells, 240);
    }

    // Adapter level: single swamp -> biomeAt is always 6 and the swamp-hut gate
    // is always true (even for candidates default rejects), while structure
    // placement and estimateFrameY stay on the shared (default) path.
    auto defaultGen = makeWorldGen(WorldGenSettings{kKnownSeed, Platform::Java, kJavaDefaultId, 8});
    auto singleGen =
        makeCubiomesWorldGenForVersion(kKnownSeed, kJavaDefaultId, WorldGenType::SingleSwamp);
    auto largeGen =
        makeCubiomesWorldGenForVersion(kKnownSeed, kJavaDefaultId, WorldGenType::LargeBiomes);
    EXPECT(defaultGen != nullptr);
    EXPECT(singleGen != nullptr);
    EXPECT(largeGen != nullptr);
    if (defaultGen && singleGen && largeGen) {
        const StructurePosition rejected = defaultGen->structurePosition(0, 0);
        EXPECT(!defaultGen->isViableSwampHut(rejected.x, rejected.z));
        EXPECT(singleGen->isViableSwampHut(rejected.x, rejected.z));
        EXPECT_EQ(singleGen->biomeAt(rejected.x, 63, rejected.z), 6);
        EXPECT_EQ(singleGen->biomeAt(15008, 63, -2784), 6);
        EXPECT_EQ(singleGen->biomeAt(-25000000, 63, 25000000), 6);

        // B-001b: SingleSwamp keeps default terrain; LargeBiomes estimateFrameY
        // now uses the large climate/terrain setup, so its value may differ
        // from default -55 (only early-stop equivalence is asserted).
        {
            const StructurePosition p = singleGen->structurePosition(29, -6);
            EXPECT_EQ(p.x, 15008);
            EXPECT_EQ(p.z, -2784);
            EXPECT_EQ(singleGen->estimateFrameY(p.x, p.z), -55);
            EXPECT_EQ(singleGen->estimateFrameY(p.x, p.z, -40), -55);
        }
        {
            const StructurePosition p = largeGen->structurePosition(29, -6);
            EXPECT_EQ(p.x, 15008);
            EXPECT_EQ(p.z, -2784);
            const int largeY = largeGen->estimateFrameY(p.x, p.z);
            EXPECT(largeY >= -64 && largeY <= 320);
            EXPECT_EQ(largeGen->estimateFrameY(p.x, p.z, largeY), largeY);
            std::printf("world types: LargeBiomes estimateFrameY(15008,-2784)=%d "
                        "(single/default=-55)\n", largeY);
        }
        EXPECT_EQ(defaultGen->biomeAt(15008, 63, -2784), 6);

        auto* sc = dynamic_cast<CubiomesWorldGen*>(singleGen.get());
        auto* lc = dynamic_cast<CubiomesWorldGen*>(largeGen.get());
        EXPECT(sc != nullptr && sc->worldType() == WorldGenType::SingleSwamp);
        EXPECT(lc != nullptr && lc->worldType() == WorldGenType::LargeBiomes);
        EXPECT(sc != nullptr && sc->javaMc() == MC_26_4);
        EXPECT(lc != nullptr && lc->javaMc() == MC_26_4);
    }

    // Bedrock ignores worldType: a retained Java-only type must not turn the
    // Bedrock map all-swamp/large; default Bedrock world generation is used.
    {
        WorldGenSettings bdef{12345, Platform::Bedrock, kBedrockModernId, 8};
        WorldGenSettings bsingle = bdef;
        bsingle.worldType = WorldGenType::SingleSwamp;
        const BiomeGrid gbDef = sampleBiomeGrid(bdef, 13000, -4000, 17000, 0, 8, 6);
        const BiomeGrid gbSingle = sampleBiomeGrid(bsingle, 13000, -4000, 17000, 0, 8, 6);
        EXPECT(gbDef.ok);
        EXPECT(gbSingle.ok);
        EXPECT_EQ(gbDef.colors.size(), 48);
        EXPECT(gbSingle.colors == gbDef.colors);
        int nonSwamp = 0;
        for (std::uint32_t c : gbSingle.colors) {
            if (c != biomeColor(6)) ++nonSwamp;
        }
        EXPECT(nonSwamp > 0);
    }
}

// ---------------------------------------------------------------------------
// B-001b: LargeBiomes climate/gate parity vs the independent cubiomes oracle,
// large-vs-default differences, erosion gate without the 1.30 upper bound, and
// world-type restoration.
// ---------------------------------------------------------------------------
void testWorldTypeLargeGateAndClimate() {
    const std::uint64_t seed = static_cast<std::uint64_t>(kKnownSeed);
    const int previousTree = gate263_tree_version();
    const int previousWorldType = gate263_world_type();
    auto oracleDefault = makeCubiomesWorldGenForVersion(kKnownSeed, 6, WorldGenType::Default);
    auto oracleLarge = makeCubiomesWorldGenForVersion(kKnownSeed, 6, WorldGenType::LargeBiomes);
    auto* od = dynamic_cast<CubiomesWorldGen*>(oracleDefault.get());
    auto* ol = dynamic_cast<CubiomesWorldGen*>(oracleLarge.get());
    EXPECT(od != nullptr && ol != nullptr);
    if (!od || !ol) {
        gate263_set_tree_version(previousTree);
        gate263_set_world_type(previousWorldType);
        return;
    }

    // Balanced deterministic chunk-centre sample (60 oracle-positive + 120
    // oracle-negative where available) drawn from placement candidates.  The
    // oracle is the independent cubiomes 26.4 LARGE_BIOMES / default generator
    // via CubiomesWorldGen::isViableSwampHut (quart y=79).
    auto collectOracle = [&](CubiomesWorldGen* oracle, std::vector<std::pair<int, int>>& chunks,
                             int& positives, int& negatives, long long& examined) {
        chunks.clear();
        positives = 0;
        negatives = 0;
        examined = 0;
        auto offer = [&](int cx, int cz) {
            for (const auto& c : chunks)
                if (c.first == cx && c.second == cz) return;
            const bool viable = oracle->isViableSwampHut(cx * 16 + 8, cz * 16 + 8);
            ++examined;
            if (viable) {
                if (positives >= 60) return;
                ++positives;
            } else {
                if (negatives >= 120) return;
                ++negatives;
            }
            chunks.push_back({cx, cz});
        };
        for (const Known& k : kKnown) offer(floorDiv(k.x, 16), floorDiv(k.z, 16));
        for (int gx = -128; gx <= 128 && !(positives >= 60 && negatives >= 120); ++gx) {
            for (int gz = -128; gz <= 128 && !(positives >= 60 && negatives >= 120); ++gz) {
                if (examined >= 40000) break;
                const auto c = java263::swampHutPlacementCandidateChunk(seed, gx, gz);
                offer(c.first, c.second);
            }
            if (examined >= 40000) break;
        }
    };

    std::vector<std::pair<int, int>> defaultChunks;
    std::vector<std::pair<int, int>> largeChunks;
    int defaultPos = 0, defaultNeg = 0, largePos = 0, largeNeg = 0;
    long long defaultExamined = 0, largeExamined = 0;
    gate263_set_world_type(static_cast<int>(WorldGenType::Default));
    gate263_set_tree_version(GATE263_TREE_264);
    gate263_init(seed);
    collectOracle(od, defaultChunks, defaultPos, defaultNeg, defaultExamined);
    collectOracle(ol, largeChunks, largePos, largeNeg, largeExamined);
    const int defaultSampled = static_cast<int>(defaultChunks.size());
    const int largeSampled = static_cast<int>(largeChunks.size());
    EXPECT(defaultSampled >= 100 && defaultSampled <= 300);
    EXPECT(largeSampled >= 100 && largeSampled <= 300);
    EXPECT(defaultPos > 0);
    EXPECT(largePos > 0);

    auto biomeBits = [&](const std::vector<std::pair<int, int>>& chunks) {
        std::vector<unsigned char> bits;
        bits.reserve(chunks.size());
        for (const auto& c : chunks) {
            const int qx = floorDiv(c.first * 16 + 8, 4);
            const int qz = floorDiv(c.second * 16 + 8, 4);
            bits.push_back(gate263_biome_at(qx, 79, qz) == GATE263_BIOME_SWAMP ? 1 : 0);
        }
        return bits;
    };

    auto evaluateGate = [&](WorldGenType wt, CubiomesWorldGen* oracle,
                            const std::vector<std::pair<int, int>>& chunks,
                            std::vector<unsigned char>& actualBits) {
        gate263_set_world_type(static_cast<int>(wt));
        gate263_set_tree_version(GATE263_TREE_264);
        gate263_init(seed);
        EXPECT_EQ(gate263_world_type(), static_cast<int>(wt));
        EXPECT_EQ(d263_world_type(), wt == WorldGenType::LargeBiomes ? 1 : 0);
        actualBits.clear();
        int mismatches = 0;
        for (const auto& c : chunks) {
            const int qx = floorDiv(c.first * 16 + 8, 4);
            const int qz = floorDiv(c.second * 16 + 8, 4);
            const bool actual = gate263_biome_at(qx, 79, qz) == GATE263_BIOME_SWAMP;
            const bool expected = oracle->isViableSwampHut(c.first * 16 + 8, c.second * 16 + 8);
            actualBits.push_back(actual ? 1 : 0);
            if (actual != expected) {
                if (mismatches < 5) {
                    std::printf("  world-type %d parity mismatch: chunk (%d,%d) "
                                "q=(%d,79,%d) gate=%d oracle=%d\n",
                                static_cast<int>(wt), c.first, c.second, qx, qz,
                                actual ? 1 : 0, expected ? 1 : 0);
                }
                ++mismatches;
            }
        }
        const int sampled = static_cast<int>(chunks.size());
        std::printf("world-type %d gate vs cubiomes oracle: sampled=%d "
                    "(pos=%d neg=%d examined=%lld) mismatches=%d\n",
                    static_cast<int>(wt), sampled, wt == WorldGenType::LargeBiomes ? largePos
                                                                                   : defaultPos,
                    wt == WorldGenType::LargeBiomes ? largeNeg : defaultNeg,
                    wt == WorldGenType::LargeBiomes ? largeExamined : defaultExamined,
                    mismatches);
        EXPECT(sampled >= 100 && sampled <= 300);
        EXPECT(mismatches * 100 <= sampled);  // >=99% agreement (0 expected)
        return mismatches;
    };

    std::vector<unsigned char> defaultBits, largeBits, defaultBitsOnLarge;
    evaluateGate(WorldGenType::Default, od, defaultChunks, defaultBits);
    defaultBitsOnLarge = biomeBits(largeChunks);

    struct CliSample {
        int x, z;
        float temp, veg, cont, ero, ridge, pslGet, pslVol;
    };
    static const int kClimatePts[][2] = {
        {15008, -2784}, {0, 0}, {13000, -4000}, {17000, 0}, {20000, 10000},
        {-50000, 30000}, {12345, -6789}, {262144, -262144}, {-262144, 262144},
        {7652592, -26905808}, {-18740992, -18206128}, {100000, 100000},
        {-100000, 50000}, {500000, -500000}, {30000000, 30000000},
        {-29999984, -29999984},
    };
    auto captureClimate = [&]() {
        std::vector<CliSample> out;
        for (const auto& p : kClimatePts) {
            CliSample s{};
            s.x = p[0];
            s.z = p[1];
            d263_climate_pos c;
            d263_climate_begin(s.x, s.z, &c);
            s.temp = d263_climate_temperature(&c);
            s.veg = d263_climate_vegetation(&c);
            s.cont = d263_climate_continent(&c);
            s.ero = d263_climate_erosion(&c);
            s.ridge = d263_climate_ridge(&c);
            s.pslGet = d263_psl_get(s.x, s.z);
            s.pslVol = d263_psl_vol(s.x, s.z);
            if (out.empty()) {
                // Staged get path is bit-identical to the public get wrappers.
                EXPECT(d263_temperature_get(s.x, 64, s.z) == s.temp);
                EXPECT(d263_vegetation_get(s.x, 64, s.z) == s.veg);
                EXPECT(d263_continents_get(s.x, 64, s.z) == s.cont);
                EXPECT(d263_erosion_get(s.x, 64, s.z) == s.ero);
                EXPECT(d263_ridges_get(s.x, 64, s.z) == s.ridge);
                EXPECT_EQ(d263_world_type(),
                          gate263_world_type() == static_cast<int>(WorldGenType::LargeBiomes) ? 1
                                                                                             : 0);
            }
            out.push_back(s);
        }
        return out;
    };
    const auto defaultCli = captureClimate();

    // Erosion gate: default keeps [0.50,1.30] + quantized lower bound; large
    // must only apply the quantized lower bound (no 1.30 upper rejection).
    auto erosionGateCheck = [&](WorldGenType wt) {
        gate263_set_world_type(static_cast<int>(wt));
        gate263_set_tree_version(GATE263_TREE_264);
        gate263_init(seed);
        int mismatch = 0, accepted = 0, high = 0;
        for (int i = 0; i < 400; ++i) {
            const int bx = ((i * 1361) % 100000) - 50000;
            const int bz = ((i * 2731) % 100000) - 50000;
            d263_climate_pos c;
            d263_climate_begin(bx, bz, &c);
            const int g = d263_climate_erosion_gate(&c);
            const float ero = d263_climate_erosion(&c);
            const long q = static_cast<long>(ero * 10000.0f);
            const bool expected = (wt == WorldGenType::LargeBiomes) ? (q > 5499)
                                                                  : (ero <= 1.30f && q > 5499);
            if ((g != 0) != expected) ++mismatch;
            if (g) ++accepted;
            if (ero > 1.30f) ++high;
        }
        std::printf("world-type %d erosion gate: 400 samples accepted=%d ero>1.30=%d "
                    "mismatches=%d\n",
                    static_cast<int>(wt), accepted, high, mismatch);
        EXPECT_EQ(mismatch, 0);
    };
    erosionGateCheck(WorldGenType::Default);

    evaluateGate(WorldGenType::LargeBiomes, ol, largeChunks, largeBits);
    EXPECT_EQ(gate263_world_type(), static_cast<int>(WorldGenType::LargeBiomes));
    const auto largeCli = captureClimate();
    erosionGateCheck(WorldGenType::LargeBiomes);

    int climateDiffs = 0, pslDiffs = 0, pslVolDiffs = 0;
    for (std::size_t i = 0; i < defaultCli.size(); ++i) {
        const auto& a = defaultCli[i];
        const auto& b = largeCli[i];
        if (a.temp != b.temp || a.veg != b.veg || a.cont != b.cont || a.ero != b.ero ||
            a.ridge != b.ridge)
            ++climateDiffs;
        if (a.pslGet != b.pslGet) ++pslDiffs;
        if (a.pslVol != b.pslVol) ++pslVolDiffs;
    }
    int biomeDiffs = 0;
    for (std::size_t i = 0; i < largeBits.size(); ++i) {
        if (largeBits[i] != defaultBitsOnLarge[i]) ++biomeDiffs;
    }
    std::printf("world-type large vs default: climate differs at %d/%zu points, "
                "psl_get %d/%zu, psl_vol %d/%zu; gate(on large sample) differs at %d/%d\n",
                climateDiffs, defaultCli.size(), pslDiffs, defaultCli.size(), pslVolDiffs,
                defaultCli.size(), biomeDiffs, largeSampled);
    EXPECT(climateDiffs > 0);
    EXPECT(pslDiffs > 0);
    EXPECT(pslVolDiffs > 0);
    EXPECT(biomeDiffs > 0);

    // Recovery/leak check: after Large, switching back to Default must
    // reproduce the earlier default gate bits and climate values exactly.
    gate263_set_world_type(static_cast<int>(WorldGenType::Default));
    gate263_set_tree_version(GATE263_TREE_264);
    gate263_init(seed);
    EXPECT_EQ(gate263_world_type(), 0);
    EXPECT_EQ(d263_world_type(), 0);
    int recoveryMismatch = 0;
    for (std::size_t i = 0; i < defaultChunks.size(); ++i) {
        const auto& c = defaultChunks[i];
        const int qx = floorDiv(c.first * 16 + 8, 4);
        const int qz = floorDiv(c.second * 16 + 8, 4);
        const bool bit = gate263_biome_at(qx, 79, qz) == GATE263_BIOME_SWAMP;
        if ((bit ? 1 : 0) != defaultBits[i]) ++recoveryMismatch;
    }
    const auto restoredCli = captureClimate();
    int restoredClimateDiffs = 0;
    for (std::size_t i = 0; i < defaultCli.size(); ++i) {
        const auto& a = defaultCli[i];
        const auto& b = restoredCli[i];
        if (a.temp != b.temp || a.veg != b.veg || a.cont != b.cont || a.ero != b.ero ||
            a.ridge != b.ridge || a.pslGet != b.pslGet || a.pslVol != b.pslVol)
            ++restoredClimateDiffs;
    }
    std::printf("world-type recovery to default: gate mismatches=%d climate diffs=%d\n",
                recoveryMismatch, restoredClimateDiffs);
    EXPECT_EQ(recoveryMismatch, 0);
    EXPECT_EQ(restoredClimateDiffs, 0);

    gate263_set_tree_version(previousTree);
    gate263_set_world_type(previousWorldType);
}

// ---------------------------------------------------------------------------
// B-001b: SearchConfig.worldType validation, SingleSwamp gate bypass/default
// terrain, and searchSwampHutExactVersion large/single behaviour + restore.
// ---------------------------------------------------------------------------
void testWorldTypeSearchAndSingle() {
    const std::uint64_t seed = static_cast<std::uint64_t>(kKnownSeed);
    const int previousTree = gate263_tree_version();
    const int previousWorldType = gate263_world_type();

    // ---- config validation: Java 0..2; Bedrock only Default -----------------
    {
        SearchConfig cfg = defaultSearchConfig();
        EXPECT(cfg.worldType == WorldGenType::Default);
        for (int wt = 0; wt <= 2; ++wt) {
            SearchConfig c = cfg;
            c.worldType = static_cast<WorldGenType>(wt);
            EXPECT(validateSearchConfig(c));
        }
        SearchConfig c = cfg;
        c.platform = Platform::Bedrock;
        c.versionId = kBedrockModernId;
        c.worldType = WorldGenType::Default;
        EXPECT(validateSearchConfig(c));
        c.worldType = WorldGenType::LargeBiomes;
        std::string reason;
        EXPECT(!validateSearchConfig(c, &reason));
        EXPECT(!reason.empty());
        c.worldType = WorldGenType::SingleSwamp;
        EXPECT(!validateSearchConfig(c));
        c.platform = Platform::Java;
        c.versionId = kJavaDefaultId;
        c.worldType = static_cast<WorldGenType>(3);
        EXPECT(validateSearchConfig(c));  // B-001c: Amplified is a Java world type
        c.worldType = static_cast<WorldGenType>(4);
        EXPECT(!validateSearchConfig(c));
        c.worldType = static_cast<WorldGenType>(-1);
        EXPECT(!validateSearchConfig(c));
        SearchConfig bad = cfg;
        bad.platform = Platform::Bedrock;
        bad.versionId = kBedrockModernId;
        bad.worldType = WorldGenType::SingleSwamp;
        const SearchOutcome o = runSearch(bad);
        EXPECT(o.error == SearchError::InvalidConfiguration);
        EXPECT_EQ(o.progress.processedRegions, 0);
    }

    // A placement candidate the default world gate rejects.
    gate263_set_world_type(0);
    gate263_set_tree_version(GATE263_TREE_264);
    gate263_init(seed);
    const float defaultTempKnown = d263_temperature_get(15008, 64, -2784);
    const float defaultEroKnown = d263_erosion_get(15008, 64, -2784);
    int badCx = 0, badCz = 0, badBase = 0, badStart = 0;
    bool foundBad = false;
    for (int gx = -8; gx <= 8 && !foundBad; ++gx) {
        for (int gz = -8; gz <= 8 && !foundBad; ++gz) {
            const auto c = java263::swampHutPlacementCandidateChunk(seed, gx, gz);
            const int cx = c.first, cz = c.second;
            const int sy = gate263_start_y(cx * 16 + 8, cz * 16 + 8);
            if (!gate263_gate(sy, 4 * cx + 2, 4 * cz + 2)) {
                badCx = cx;
                badCz = cz;
                badStart = sy;
                badBase = gate263_baseheight(cx * 16 + 8, cz * 16 + 8);
                foundBad = true;
            }
        }
    }
    EXPECT(foundBad);

    // ---- SingleSwamp gate bypass; default terrain/start_y preserved --------
    gate263_set_world_type(static_cast<int>(WorldGenType::SingleSwamp));
    EXPECT_EQ(gate263_world_type(), 2);
    EXPECT_EQ(d263_world_type(), 0);
    gate263_set_tree_version(GATE263_TREE_264);
    gate263_init(seed);
    EXPECT_EQ(gate263_world_type(), 2);
    EXPECT_EQ(d263_world_type(), 0);
    if (foundBad) {
        const int qx = 4 * badCx + 2;
        const int qz = 4 * badCz + 2;
        EXPECT_EQ(gate263_biome_at(qx, 79, qz), 6);
        EXPECT_EQ(gate263_biome_at(qx, -17, qz), 6);
        EXPECT_EQ(gate263_precheck(qx, qz), 1);
        EXPECT_EQ(gate263_gate(badStart, qx, qz), 1);
        EXPECT_EQ(gate263_gate(-64, qx, qz), 1);
        int64_t zero[6] = {0, 0, 0, 0, 0, 0};
        EXPECT_EQ(gate263_bool_is_swamp(zero), 1);
        EXPECT_EQ(gate263_baseheight(badCx * 16 + 8, badCz * 16 + 8), badBase);
        EXPECT_EQ(gate263_start_y(badCx * 16 + 8, badCz * 16 + 8), badStart);
    }
    EXPECT(d263_temperature_get(15008, 64, -2784) == defaultTempKnown);
    EXPECT(d263_erosion_get(15008, 64, -2784) == defaultEroKnown);
    // World type and RTree/tree version are independent.
    gate263_set_tree_version(GATE263_TREE_263);
    EXPECT_EQ(gate263_world_type(), 2);
    if (foundBad)
        EXPECT_EQ(gate263_gate(badStart, 4 * badCx + 2, 4 * badCz + 2), 1);
    gate263_set_tree_version(GATE263_TREE_264);
    if (foundBad)
        EXPECT_EQ(gate263_gate(badStart, 4 * badCx + 2, 4 * badCz + 2), 1);

    // ---- searchSwampHutExactVersion: Large differs from Default; restore ----
    // Pre-set a non-default world type to prove every call restores whatever
    // was selected before it (not hard-coded Default).
    gate263_set_world_type(static_cast<int>(WorldGenType::LargeBiomes));
    gate263_set_tree_version(GATE263_TREE_264);
    gate263_init(seed);
    int comparingHalf = 0;
    java263::ExactSearchResult defaultRes;
    java263::ExactSearchResult largeRes;
    for (int half : {2048, 4096, 8192}) {
        defaultRes = java263::searchSwampHutExactVersion(
            seed, 15008 - half, 15008 + half, -2784 - half, -2784 + half, -40, 6, false,
            -64, 0, nullptr, {}, nullptr, WorldGenType::Default);
        EXPECT_EQ(gate263_world_type(), 1);
        EXPECT_EQ(gate263_tree_version(), GATE263_TREE_264);
        EXPECT_EQ(d263_world_type(), 1);
        largeRes = java263::searchSwampHutExactVersion(
            seed, 15008 - half, 15008 + half, -2784 - half, -2784 + half, -40, 6, false,
            -64, 0, nullptr, {}, nullptr, WorldGenType::LargeBiomes);
        EXPECT_EQ(gate263_world_type(), 1);
        EXPECT_EQ(gate263_tree_version(), GATE263_TREE_264);
        bool differs = defaultRes.gatePasses != largeRes.gatePasses ||
                       defaultRes.hits.size() != largeRes.hits.size();
        if (!differs) {
            for (std::size_t i = 0; i < defaultRes.hits.size(); ++i) {
                const auto& a = defaultRes.hits[i];
                const auto& b = largeRes.hits[i];
                if (a.x0 != b.x0 || a.z0 != b.z0 || a.hpos != b.hpos ||
                    a.start_y != b.start_y) {
                    differs = true;
                    break;
                }
            }
        }
        if (differs) {
            comparingHalf = half;
            break;
        }
    }
    EXPECT(comparingHalf != 0);
    std::printf("world-type search: half=%d default hits=%zu gatePasses=%lld | "
                "large hits=%zu gatePasses=%lld\n",
                comparingHalf, defaultRes.hits.size(),
                static_cast<long long>(defaultRes.gatePasses), largeRes.hits.size(),
                static_cast<long long>(largeRes.gatePasses));
    bool defaultKnownHit = false;
    for (const auto& h : defaultRes.hits) {
        if (h.x0 == 15008 && h.z0 == -2784 && h.hpos == -54) defaultKnownHit = true;
    }
    EXPECT(defaultKnownHit);
    for (const auto& h : largeRes.hits) {
        EXPECT(h.gate_ok);
        EXPECT(h.hpos >= -64 && h.hpos <= -40);
    }

    // ---- SingleSwamp fast: skip climate gate, default terrain; runs cleanly -
    gate263_set_world_type(static_cast<int>(WorldGenType::SingleSwamp));
    gate263_set_tree_version(GATE263_TREE_264);
    gate263_init(seed);
    const auto singleFast = java263::searchSwampHutExactVersion(
        seed, 15008 - 256, 15008 + 256, -2784 - 256, -2784 + 256, -40, 6, false, -64, 2,
        nullptr, {}, nullptr, WorldGenType::SingleSwamp);
    EXPECT_EQ(singleFast.processed, singleFast.total);
    EXPECT(!singleFast.cancelled);
    EXPECT(singleFast.candidates >= 1);
    EXPECT_EQ(gate263_world_type(), 2);
    EXPECT_EQ(gate263_tree_version(), GATE263_TREE_264);
    bool singleTarget = false;
    for (const auto& h : singleFast.hits) {
        EXPECT(h.gate_ok);
        EXPECT(h.hpos >= -64 && h.hpos <= -40);
        if (h.x0 == 15008 && h.z0 == -2784 && h.hpos == -54) singleTarget = true;
    }
    EXPECT(singleTarget);
    std::printf("world-type single fast r=256: candidates=%lld gatePasses=%lld hits=%zu "
                "target=%d\n",
                static_cast<long long>(singleFast.candidates),
                static_cast<long long>(singleFast.gatePasses), singleFast.hits.size(),
                singleTarget ? 1 : 0);

    // ---- SingleSwamp exhaustive skips the precheck: a default-rejected
    // candidate becomes a gate pass + hit; Default still rejects it. ----------
    if (foundBad) {
        gate263_set_world_type(static_cast<int>(WorldGenType::SingleSwamp));
        gate263_init(seed);
        const auto singleExh = java263::searchSwampHutExactVersion(
            seed, badCx * 16, badCx * 16, badCz * 16, badCz * 16, 320, 6, false, -64, 1,
            nullptr, {}, nullptr, WorldGenType::SingleSwamp);
        EXPECT_EQ(singleExh.candidates, 1);
        EXPECT_EQ(singleExh.gatePasses, 1);
        EXPECT_EQ(singleExh.hits.size(), 1u);
        gate263_set_world_type(static_cast<int>(WorldGenType::LargeBiomes));
        gate263_init(seed);
        const auto defaultExh = java263::searchSwampHutExactVersion(
            seed, badCx * 16, badCx * 16, badCz * 16, badCz * 16, 320, 6, false, -64, 1,
            nullptr, {}, nullptr, WorldGenType::Default);
        EXPECT_EQ(defaultExh.candidates, 1);
        EXPECT_EQ(defaultExh.gatePasses, 0);
        EXPECT_EQ(defaultExh.hits.size(), 0u);
        EXPECT_EQ(gate263_world_type(), 1);  // restored to previous LargeBiomes
        std::printf("world-type exhaustive bypass chunk (%d,%d): single gatePasses=%lld "
                    "hits=%zu | default gatePasses=%lld hits=%zu\n",
                    badCx, badCz, static_cast<long long>(singleExh.gatePasses),
                    singleExh.hits.size(), static_cast<long long>(defaultExh.gatePasses),
                    defaultExh.hits.size());
    }

    gate263_set_tree_version(previousTree);
    gate263_set_world_type(previousWorldType);
}

// ---------------------------------------------------------------------------
// Cancellation, SearchJob state machine, restart, invalid-config errors
// ---------------------------------------------------------------------------
void testCancellationAndJob() {
    const std::int64_t defaultRegions = regionCount(defaultSearchConfig());
    EXPECT_EQ(defaultRegions, 1050625LL);

    // A) cancel flag already set before runSearch: nothing processed.
    {
        SearchConfig cfg = defaultSearchConfig();
        cfg.seed = kKnownSeed;
        cfg.threads = 12;
        std::atomic<bool> cancel{true};
        ProgressLog log;
        const SearchOutcome out =
            runSearch(cfg, &cancel, [&log](const SearchProgress& p) { log.add(p); });
        EXPECT(out.error == SearchError::None);
        EXPECT(out.cancelled);
        EXPECT(out.progress.cancelled);
        EXPECT(!out.progress.completed);
        EXPECT_EQ(out.progress.processedRegions, 0);
        EXPECT_EQ(out.progress.totalRegions, defaultRegions);
        EXPECT(out.hits.empty());
        const std::vector<SearchProgress> events = log.snapshot();
        EXPECT(!events.empty());
        if (!events.empty()) {
            EXPECT(events.back().cancelled);
            EXPECT(!events.back().completed);
            EXPECT_EQ(events.back().processedRegions, 0);
            EXPECT_EQ(events.back().totalRegions, defaultRegions);
        }
        std::printf("Java cancel-before-start: cancelled=%d processed=%lld\n",
                    out.cancelled ? 1 : 0,
                    static_cast<long long>(out.progress.processedRegions));
    }

    // B) SearchJob state, mid-run cancellation, takeOutcome() semantics.
    SearchConfig big = defaultSearchConfig();
    big.seed = 0;
    big.centerX = 0;
    big.centerZ = 0;
    big.radius = 524287;  // blocks -> regions -1024..1023 (4,194,304)
    big.threads = 2;
    EXPECT_EQ(regionCount(big), 4194304LL);

    SearchJob job;
    EXPECT(!job.isRunning());
    EXPECT(!job.isFinished());
    {
        const SearchOutcome pristine = job.takeOutcome();
        EXPECT(pristine.hits.empty());
        EXPECT(!pristine.progress.completed);
        EXPECT_EQ(pristine.progress.totalRegions, 0);
    }
    EXPECT(job.start(big));
    EXPECT(job.isRunning());
    EXPECT(!job.isFinished());
    EXPECT(!job.start(big));  // a second start while running must be refused

    bool sawProgress = false;
    const auto waitStart = std::chrono::steady_clock::now();
    while (!sawProgress && elapsedSince(waitStart) < 4.0) {
        const SearchProgress p = job.progress();
        if (p.processedRegions > 0) {
            sawProgress = true;
            EXPECT_EQ(p.totalRegions, 4194304LL);
            EXPECT(p.processedRegions <= p.totalRegions);
            EXPECT(!p.completed);
            EXPECT(!p.cancelled);
            EXPECT(p.hits >= 0);
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    EXPECT(sawProgress);
    EXPECT(job.isRunning());

    const auto cancelStart = std::chrono::steady_clock::now();
    job.requestCancel();
    job.wait();
    const double cancelSeconds = elapsedSince(cancelStart);
    std::printf("cancel mid-run: progress=%lld/%lld, cancel->wait %.3fs\n",
                static_cast<long long>(job.progress().processedRegions),
                static_cast<long long>(job.progress().totalRegions), cancelSeconds);
    EXPECT(cancelSeconds < 5.0);
    EXPECT(job.isFinished());
    EXPECT(!job.isRunning());

    SearchOutcome outcome = job.takeOutcome();
    printOutcome("cancelled outcome", outcome);
    EXPECT(outcome.error == SearchError::None);
    EXPECT(outcome.cancelled);
    EXPECT(outcome.progress.cancelled);
    EXPECT(!outcome.progress.completed);
    EXPECT(outcome.progress.processedRegions < outcome.progress.totalRegions);
    EXPECT_EQ(outcome.progress.hits, static_cast<int>(outcome.hits.size()));

    {
        const SearchOutcome second = job.takeOutcome();
        EXPECT(second.hits.empty());
        EXPECT(!second.progress.completed);
        EXPECT_EQ(second.progress.totalRegions, 0);
    }
    {
        const SearchProgress after = job.progress();
        EXPECT(after.cancelled);
        EXPECT_EQ(after.processedRegions, outcome.progress.processedRegions);
        EXPECT_EQ(after.totalRegions, 4194304LL);
    }

    // C) restart the same SearchJob after cancellation: no stale hits leak.
    SearchConfig small = defaultSearchConfig();
    small.seed = kKnownSeed;
    small.centerX = 15008;
    small.centerZ = -2784;
    small.radius = 0;
    small.threads = 1;
    EXPECT(job.start(small));
    job.wait();
    EXPECT(job.isFinished());
    EXPECT(!job.isRunning());
    outcome = job.takeOutcome();
    EXPECT(outcome.error == SearchError::None);
    EXPECT(!outcome.cancelled);
    EXPECT(outcome.progress.completed);
    EXPECT_EQ(outcome.progress.processedRegions, 1);
    EXPECT_EQ(outcome.progress.totalRegions, 1);
    EXPECT_EQ(outcome.hits.size(), 1);
    if (outcome.hits.size() == 1) {
        EXPECT_EQ(outcome.hits[0].approxY, -54);
        EXPECT_EQ(outcome.hits[0].x, 15008);
        EXPECT_EQ(outcome.hits[0].z, -2784);
        EXPECT(tpCommand(outcome.hits[0]) == "/tp 15008 -54 -2784");
    }

    // D) invalid configuration through runSearch and SearchJob: error, not a crash.
    {
        SearchConfig invalid = defaultSearchConfig();
        invalid.centerX = kWorldBorder + 1;
        const SearchOutcome direct = runSearch(invalid);
        EXPECT(direct.error == SearchError::InvalidConfiguration);
        EXPECT(direct.hits.empty());
        EXPECT(!direct.progress.completed);
        EXPECT(!direct.cancelled);
        EXPECT_EQ(direct.progress.totalRegions, 0);

        SearchConfig badY = defaultSearchConfig();
        badY.lowYThreshold = 321;
        const SearchOutcome directY = runSearch(badY);
        EXPECT(directY.error == SearchError::InvalidConfiguration);
        EXPECT(directY.hits.empty());

        // runSearch rejects unknown / cross-platform version ids even though
        // validateSearchConfig itself only covers the geometry/limit fields.
        SearchConfig badVersion = defaultSearchConfig();
        badVersion.versionId = 9999;
        const SearchOutcome directV = runSearch(badVersion);
        EXPECT(directV.error == SearchError::InvalidConfiguration);
        EXPECT(directV.hits.empty());
        badVersion.versionId = 104;
        const SearchOutcome directCross = runSearch(badVersion);
        EXPECT(directCross.error == SearchError::InvalidConfiguration);

        SearchJob errorJob;
        EXPECT(errorJob.start(invalid));
        errorJob.wait();
        EXPECT(errorJob.isFinished());
        const SearchOutcome fromJob = errorJob.takeOutcome();
        EXPECT(fromJob.error == SearchError::InvalidConfiguration);
        EXPECT(!fromJob.progress.completed);
        EXPECT(!fromJob.cancelled);
        EXPECT(fromJob.hits.empty());
        std::printf("invalid config: error=%d, hits=%zu, completed=%d\n",
                    static_cast<int>(fromJob.error), fromJob.hits.size(),
                    fromJob.progress.completed ? 1 : 0);
    }

    // E) destructor of a running SearchJob cancels and joins promptly.
    {
        const auto destructStart = std::chrono::steady_clock::now();
        {
            SearchJob scoped;
            SearchConfig c = big;
            c.seed = 7;
            EXPECT(scoped.start(c));
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
        }
        const double destructSeconds = elapsedSince(destructStart);
        std::printf("SearchJob destructor while running: %.3fs\n", destructSeconds);
        EXPECT(destructSeconds < 5.0);
    }
}

// ---------------------------------------------------------------------------
// Java native exact tier: all 7 version groups, all ranges.  Fast tier = native
// lossy candidate discovery + exact predictor; exhaustive tier = lossless
// precheck only.  These tests also serve as the 11-point public oracle.
// ---------------------------------------------------------------------------
void testLowyExactPrecisionTier() {
    // ---- 11 public reference points: exact Y for 26.2 (version id 1) -------
    // M33Galaxy/LowYSwampHut README §4.2; archive CLI `hut` confirms Y and dir.
    struct Ref {
        int x;
        int z;
        int y;
    };
    const Ref refs[] = {
        {-18740992, -18206128, -54}, {15008, -2784, -54},       {7652592, -26905808, -43},
        {-12547840, 13669712, -43},  {8248000, 17264960, -44},  {12008512, -681920, -47},
        {-27133216, 20324032, -46},  {29190240, -12559360, -53}, {14535024, -18059072, -47},
        {-13654720, -21911344, -53}, {-18756416, 6244480, -43},
    };
    int exactRefs = 0;
    const auto refStart = std::chrono::steady_clock::now();
    for (const Ref& r : refs) {
        SearchConfig cfg = defaultSearchConfig();
        cfg.seed = kKnownSeed;
        cfg.versionId = 1;  // 26.2
        cfg.centerX = r.x;
        cfg.centerZ = r.z;
        cfg.radius = 0;
        cfg.threads = 1;
        EXPECT_EQ(regionCount(cfg), 1LL);
        ProgressLog log;
        const SearchOutcome o =
            runSearch(cfg, nullptr, [&log](const SearchProgress& p) { log.add(p); });
        EXPECT(o.error == SearchError::None);
        EXPECT(!o.cancelled);
        EXPECT(o.progress.completed);
        EXPECT(!o.progress.cancelled);
        EXPECT(!o.progress.coveragePhase);
        EXPECT_EQ(o.progress.totalRegions, 1);
        EXPECT_EQ(o.progress.processedRegions, 1);
        EXPECT_EQ(o.progress.hits, 1);
        EXPECT_EQ(o.hits.size(), 1);
        if (o.hits.size() == 1) {
            const SearchHit& h = o.hits[0];
            EXPECT_EQ(h.x, r.x);
            EXPECT_EQ(h.z, r.z);
            EXPECT_EQ(h.approxY, r.y);  // exact footprint avg_y, not the -55 estimate
            EXPECT(tpCommand(h) == "/tp " + std::to_string(r.x) + " " + std::to_string(r.y) +
                                       " " + std::to_string(r.z));
            if (h.x == r.x && h.z == r.z && h.approxY == r.y) ++exactRefs;
        }
        const std::vector<SearchProgress> events = log.snapshot();
        EXPECT(!log.overlapped.load());
        EXPECT(events.size() >= 2);
        if (!events.empty()) {
            EXPECT(events.back().completed);
            EXPECT(!events.back().cancelled);
            EXPECT_EQ(events.back().processedRegions, 1);
            EXPECT_EQ(events.back().hits, 1);
        }
    }
    std::printf("LowY exact 11 reference points (26.2, id 1): exact=%d/11 elapsed=%.2fs\n",
                exactRefs, elapsedSince(refStart));
    EXPECT_EQ(exactRefs, 11);

    // ---- default range (centre 0/0, r=262144 -> 1,050,625 regions) ---------
    // Every supported group must yield exactly the one hit (15008,-54,-2784).
    const int exactIds[4] = {0, 1, 2, 3};
    SearchOutcome byId[4];
    for (int i = 0; i < 4; ++i) {
        const int id = exactIds[i];
        SearchConfig cfg = defaultSearchConfig();
        cfg.seed = kKnownSeed;
        cfg.versionId = id;
        cfg.threads = 0;  // auto -> hardware concurrency
        ProgressLog log;
        const auto start = std::chrono::steady_clock::now();
        byId[i] = runSearch(cfg, nullptr, [&log](const SearchProgress& p) { log.add(p); });
        const double elapsed = elapsedSince(start);
        const SearchOutcome& o = byId[i];
        std::printf(
            "LowY exact default range version=%d: hits=%zu elapsed=%.3fs processed=%lld/%lld\n",
            id, o.hits.size(), elapsed, static_cast<long long>(o.progress.processedRegions),
            static_cast<long long>(o.progress.totalRegions));
        EXPECT(o.error == SearchError::None);
        EXPECT(!o.cancelled);
        EXPECT(o.progress.completed);
        EXPECT(!o.progress.cancelled);
        EXPECT(!o.progress.coveragePhase);
        EXPECT_EQ(o.progress.totalRegions, 1050625LL);
        EXPECT_EQ(o.progress.processedRegions, 1050625LL);
        EXPECT_EQ(o.progress.hits, 1);
        EXPECT_EQ(o.hits.size(), 1);
        if (o.hits.size() == 1) {
            EXPECT_EQ(o.hits[0].x, 15008);
            EXPECT_EQ(o.hits[0].z, -2784);
            EXPECT_EQ(o.hits[0].approxY, -54);  // exact Y, not the -55 estimate
            EXPECT(tpCommand(o.hits[0]) == "/tp 15008 -54 -2784");
        }
        const std::vector<SearchProgress> events = log.snapshot();
        EXPECT(!log.overlapped.load());
        EXPECT(events.size() >= 2);
        bool monotonic = true;
        for (std::size_t e = 0; e < events.size(); ++e) {
            if (events[e].totalRegions != 1050625LL || events[e].processedRegions < 0 ||
                events[e].processedRegions > events[e].totalRegions || events[e].hits < 0 ||
                events[e].hits > 1) {
                monotonic = false;
            }
            if (e + 1 < events.size()) {
                if (events[e].completed || events[e].cancelled ||
                    events[e].processedRegions > events[e + 1].processedRegions ||
                    events[e].hits > events[e + 1].hits) {
                    monotonic = false;
                }
            }
        }
        EXPECT(monotonic);
        if (!events.empty()) {
            EXPECT(events.back().completed);
            EXPECT(!events.back().cancelled);
            EXPECT_EQ(events.back().processedRegions, 1050625LL);
            EXPECT_EQ(events.back().hits, 1);
            EXPECT_EQ(events.back().hits, o.progress.hits);
            EXPECT_EQ(events.back().processedRegions, o.progress.processedRegions);
        }
    }

    // ---- origin filter: effective bounds are inclusive on both axes --------
    // The exact engine scans whole regions; a hit outside the effective block
    // square must be filtered and must not be counted in progress.hits.
    {
        struct Boundary {
            const char* name;
            long long cx;
            long long cz;
            long long radius;
            int expectHits;
            long long expectRegions;
        };
        const Boundary cases[] = {
            {"x max boundary included", 14908, -2784, 100, 1, 2},
            {"x max boundary excluded", 14908, -2784, 99, 0, 2},
            {"z max boundary included", 15008, -2884, 100, 1, 1},
            {"z max boundary excluded", 15008, -2884, 99, 0, 1},
        };
        for (const Boundary& c : cases) {
            SearchConfig cfg = defaultSearchConfig();
            cfg.seed = kKnownSeed;
            cfg.versionId = 1;
            cfg.centerX = c.cx;
            cfg.centerZ = c.cz;
            cfg.radius = c.radius;
            cfg.threads = 1;
            EXPECT_EQ(regionCount(cfg), c.expectRegions);
            const SearchOutcome o = runSearch(cfg);
            EXPECT(o.error == SearchError::None);
            EXPECT(!o.cancelled);
            EXPECT(o.progress.completed);
            EXPECT_EQ(o.progress.totalRegions, c.expectRegions);
            EXPECT_EQ(o.progress.processedRegions, c.expectRegions);
            EXPECT_EQ(static_cast<int>(o.hits.size()), c.expectHits);
            EXPECT_EQ(o.progress.hits, c.expectHits);
            for (const SearchHit& h : o.hits) {
                EXPECT(std::llabs(static_cast<long long>(h.x) - c.cx) <= c.radius);
                EXPECT(std::llabs(static_cast<long long>(h.z) - c.cz) <= c.radius);
            }
            if (c.expectHits == 1 && !o.hits.empty()) {
                EXPECT_EQ(o.hits[0].x, 15008);
                EXPECT_EQ(o.hits[0].z, -2784);
                EXPECT_EQ(o.hits[0].approxY, -54);
            }
            if (o.hits.size() != static_cast<std::size_t>(c.expectHits)) {
                std::fprintf(stderr, "FAIL exact boundary case '%s': hits=%zu expected=%d\n",
                             c.name, o.hits.size(), c.expectHits);
            }
        }
    }

    // ---- thread determinism: 26.2 default range, 1 vs 4 threads ------------
    {
        SearchConfig cfg = defaultSearchConfig();
        cfg.seed = kKnownSeed;
        cfg.versionId = 1;
        cfg.threads = 1;
        const auto start = std::chrono::steady_clock::now();
        const SearchOutcome one = runSearch(cfg);
        const double oneSeconds = elapsedSince(start);
        cfg.threads = 4;
        const auto start4 = std::chrono::steady_clock::now();
        const SearchOutcome four = runSearch(cfg);
        const double fourSeconds = elapsedSince(start4);
        std::printf("LowY exact determinism: threads=1 %.3fs, threads=4 %.3fs, sameHits=%d\n",
                    oneSeconds, fourSeconds, sameHits(one.hits, four.hits) ? 1 : 0);
        EXPECT(one.error == SearchError::None && four.error == SearchError::None);
        EXPECT(one.progress.completed && four.progress.completed);
        EXPECT_EQ(one.progress.processedRegions, 1050625LL);
        EXPECT_EQ(four.progress.processedRegions, 1050625LL);
        EXPECT_EQ(one.hits.size(), 1);
        EXPECT_EQ(four.hits.size(), 1);
        EXPECT(sameHits(one.hits, four.hits));
        EXPECT(sameHits(one.hits, byId[1].hits));
        EXPECT(!one.hits.empty() && one.hits[0].approxY == -54 && one.hits[0].x == 15008 &&
               one.hits[0].z == -2784);
    }

    // ---- 26.4 (id 6) now also native: cubiomes discovery + native refine Y=-54 ----
    {
        SearchConfig cfg = defaultSearchConfig();
        cfg.seed = kKnownSeed;
        cfg.versionId = 6;
        cfg.threads = 0;
        const auto start = std::chrono::steady_clock::now();
        const SearchOutcome o = runSearch(cfg);
        const double elapsed = elapsedSince(start);
        std::printf("26.4 (id 6) native refine: hits=%zu Y=%d elapsed=%.3fs\n", o.hits.size(),
                    o.hits.empty() ? 0 : o.hits[0].approxY, elapsed);
        EXPECT(o.error == SearchError::None);
        EXPECT(!o.cancelled);
        EXPECT(o.progress.completed);
        EXPECT_EQ(o.progress.totalRegions, 1050625LL);
        EXPECT_EQ(o.progress.processedRegions, 1050625LL);
        EXPECT_EQ(o.hits.size(), 1);
        if (!o.hits.empty()) {
            EXPECT_EQ(o.hits[0].x, 15008);
            EXPECT_EQ(o.hits[0].z, -2784);
            EXPECT_EQ(o.hits[0].approxY, -54);  // native exact HPos after refine
            EXPECT(tpCommand(o.hits[0]) == "/tp 15008 -54 -2784");
        }
    }

    // ---- pre-set cancel flag on supported 26.2: cancelled quickly ----------
    {
        SearchConfig cfg = defaultSearchConfig();
        cfg.seed = kKnownSeed;
        cfg.versionId = 1;
        cfg.threads = 12;
        std::atomic<bool> cancel{true};
        ProgressLog log;
        const auto start = std::chrono::steady_clock::now();
        const SearchOutcome o =
            runSearch(cfg, &cancel, [&log](const SearchProgress& p) { log.add(p); });
        const double elapsed = elapsedSince(start);
        std::printf("LowY exact cancel-before-start: cancelled=%d processed=%lld elapsed=%.4fs\n",
                    o.cancelled ? 1 : 0, static_cast<long long>(o.progress.processedRegions),
                    elapsed);
        EXPECT(o.error == SearchError::None);
        EXPECT(o.cancelled);
        EXPECT(o.progress.cancelled);
        EXPECT(!o.progress.completed);
        EXPECT_EQ(o.progress.totalRegions, 1050625LL);
        EXPECT_EQ(o.progress.processedRegions, 0);
        EXPECT_EQ(o.progress.hits, 0);
        EXPECT(o.hits.empty());
        EXPECT(elapsed < 1.0);
        const std::vector<SearchProgress> events = log.snapshot();
        EXPECT(!events.empty());
        if (!events.empty()) {
            EXPECT(events.back().cancelled);
            EXPECT(!events.back().completed);
            EXPECT_EQ(events.back().processedRegions, 0);
            EXPECT_EQ(events.back().totalRegions, 1050625LL);
            EXPECT_EQ(events.back().hits, 0);
        }
    }

    // ---- mid-run cancel between bands via SearchJob on the exact path ------
    {
        SearchConfig cfg = defaultSearchConfig();
        cfg.seed = kKnownSeed;
        cfg.versionId = 1;
        cfg.centerX = 0;
        cfg.centerZ = 0;
        cfg.radius = 1048576;  // -> regions -2048..2048 = 16,785,409
        cfg.threads = 1;
        EXPECT_EQ(regionCount(cfg), 16785409LL);
        SearchJob job;
        EXPECT(job.start(cfg));
        const auto waitStart = std::chrono::steady_clock::now();
        bool sawProgress = false;
        while (elapsedSince(waitStart) < 5.0) {
            const SearchProgress p = job.progress();
            if (p.processedRegions > 0) {
                sawProgress = true;
                EXPECT_EQ(p.totalRegions, 16785409LL);
                EXPECT(p.processedRegions < p.totalRegions);
                EXPECT(!p.completed);
                EXPECT(!p.cancelled);
                break;
            }
            if (job.isFinished()) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        const auto cancelStart = std::chrono::steady_clock::now();
        job.requestCancel();
        job.wait();
        const double cancelSeconds = elapsedSince(cancelStart);
        const SearchOutcome o = job.takeOutcome();
        std::printf(
            "LowY exact mid-run cancel: sawProgress=%d processed=%lld/%lld cancel->wait=%.3fs\n",
            sawProgress ? 1 : 0, static_cast<long long>(o.progress.processedRegions),
            static_cast<long long>(o.progress.totalRegions), cancelSeconds);
        EXPECT(sawProgress);
        EXPECT(job.isFinished());
        EXPECT(cancelSeconds < 2.0);
        EXPECT(o.error == SearchError::None);
        EXPECT(o.cancelled);
        EXPECT(o.progress.cancelled);
        EXPECT(!o.progress.completed);
        EXPECT_EQ(o.progress.totalRegions, 16785409LL);
        EXPECT(o.progress.processedRegions > 0);
        EXPECT(o.progress.processedRegions < o.progress.totalRegions);
        EXPECT_EQ(o.progress.hits, static_cast<int>(o.hits.size()));
    }

    // ---- a throwing progress callback is an internal failure ---------------
    {
        SearchConfig cfg = defaultSearchConfig();
        cfg.seed = kKnownSeed;
        cfg.versionId = 1;
        cfg.centerX = 15008;
        cfg.centerZ = -2784;
        cfg.radius = 0;
        cfg.threads = 1;
        int calls = 0;
        const SearchOutcome o =
            runSearch(cfg, nullptr, [&calls](const SearchProgress&) {
                ++calls;
                throw std::runtime_error("progress callback failure");
            });
        std::printf("LowY exact throwing progress callback: error=%d calls=%d\n",
                    static_cast<int>(o.error), calls);
        EXPECT(o.error == SearchError::InternalError);
        EXPECT(!o.cancelled);
        EXPECT(!o.progress.completed);
        EXPECT(!o.progress.cancelled);
        EXPECT(o.hits.empty());
        EXPECT_EQ(o.progress.hits, 0);
        EXPECT(calls >= 1);
    }
}


// ---------------------------------------------------------------------------
// v0.3.1: Bedrock pre-1.20.50 96-block horizontal limit (MCPE-102197) + wiring
// ---------------------------------------------------------------------------
void testV031Bedrock96AndJavaFallback() {
    // ---- model / version mapping -------------------------------------------
    EXPECT_EQ(kPre12050HorizontalRadius, 96);
    for (int idx : {7, 8, 9}) EXPECT(bedrockGroupUsesPre12050HorizontalLimit(idx));
    for (int idx : {-1, 0, 1, 2, 3, 4, 5, 6, 10, 11, 12, 13, 14, 15, 16, 17, 100})
        EXPECT(!bedrockGroupUsesPre12050HorizontalLimit(idx));
    for (const VersionInfo& v : allVersions()) {
        if (v.platform != Platform::Bedrock) continue;
        const bool expected = v.bedrockIndex >= 7 && v.bedrockIndex <= 9;
        EXPECT((bedrockGroupUsesPre12050HorizontalLimit(v.bedrockIndex) ? 1 : 0) ==
               (expected ? 1 : 0));
    }

    // The flag only takes effect for non-legacy models at D >= 6.
    for (int d : {6, 7, 8, 9, 10, 11, 12}) {
        const BedrockSpawnModel m = bedrockSpawnModel(false, d, true);
        EXPECT(m.pre12050HorizontalLimit);
        EXPECT(m.usesPre12050HorizontalLimit());
        EXPECT_EQ(m.outerRadius, 128);
        EXPECT_EQ(m.chunkTaxicabLimit, d - 1);
        EXPECT(!m.legacySpawn);
    }
    for (int d : {4, 5}) {
        const BedrockSpawnModel m = bedrockSpawnModel(false, d, true);
        EXPECT(!m.pre12050HorizontalLimit);
        EXPECT(!m.usesPre12050HorizontalLimit());
    }
    {
        const BedrockSpawnModel off = bedrockSpawnModel(false, 8, false);
        EXPECT(!off.pre12050HorizontalLimit);
        const BedrockSpawnModel legacy = bedrockSpawnModel(true, 8, true);
        EXPECT(!legacy.pre12050HorizontalLimit);
        EXPECT_EQ(legacy.outerRadius, 54);
        const BedrockSpawnModel mixed = bedrockSpawnModel(false, 8,
            bedrockGroupUsesPre12050HorizontalLimit(10));
        EXPECT(!mixed.pre12050HorizontalLimit);
        const BedrockSpawnModel modern = bedrockSpawnModel(false, 8,
            bedrockGroupUsesPre12050HorizontalLimit(16));
        EXPECT(!modern.pre12050HorizontalLimit);
    }

    // ---- direct solver boundary semantics -----------------------------------
    // Hut (0,0): chunk (0,0), NW-centre block (7,7).  D=8 model: outer 128,
    // taxicab 7, plus 96 around (7,7).
    const std::vector<BedrockHut> one = {{0, 0}};
    auto cov = [](const std::vector<BedrockHut>& hs, BlockBounds b,
                  const BedrockSpawnModel& m) {
        return findBestBedrockCoverage(hs, b, m, nullptr);
    };
    const BedrockSpawnModel m96 = bedrockSpawnModel(false, 8, true);
    const BedrockSpawnModel mNo = bedrockSpawnModel(false, 8, false);
    const BedrockSpawnModel mD5 = bedrockSpawnModel(false, 5, true);

    // Positive x boundary: (103,7) is exactly 96 from (7,7) and otherwise legal.
    {
        const BedrockCoverage c = cov(one, BlockBounds{103, 103, 7, 7}, m96);
        EXPECT(c.valid);
        EXPECT_EQ(c.count, 1);
        EXPECT_EQ(c.centerX, 103);
        EXPECT_EQ(c.centerZ, 7);
        EXPECT_EQ(c.huts.size(), 1);
    }
    // (104,7) is 97 from the NW centre -> rejected only when 96 is active.
    {
        const BedrockCoverage c = cov(one, BlockBounds{104, 104, 7, 7}, m96);
        EXPECT(!c.valid);
        EXPECT_EQ(c.count, 0);
        EXPECT_EQ(c.totalHuts, 1);
        const BedrockCoverage n = cov(one, BlockBounds{104, 104, 7, 7}, mNo);
        EXPECT(n.valid);
        EXPECT_EQ(n.count, 1);
        EXPECT_EQ(n.centerX, 104);
        EXPECT_EQ(n.centerZ, 7);
    }
    // Negative x boundary: (-89,7) exactly 96 away; (-90,7) is 97 away.
    {
        const BedrockCoverage c = cov(one, BlockBounds{-89, -89, 7, 7}, m96);
        EXPECT(c.valid);
        EXPECT_EQ(c.count, 1);
        EXPECT_EQ(c.centerX, -89);
        EXPECT_EQ(c.centerZ, 7);
        const BedrockCoverage bad = cov(one, BlockBounds{-90, -90, 7, 7}, m96);
        EXPECT(!bad.valid);
        EXPECT_EQ(bad.count, 0);
        const BedrockCoverage n = cov(one, BlockBounds{-90, -90, 7, 7}, mNo);
        EXPECT(n.valid);
        EXPECT_EQ(n.count, 1);
    }
    // (-104,0) is a legal 24..128/taxicab centre without 96, but its distance
    // to the NW centre (7,7) is sqrt(12370) > 96.
    {
        const BedrockCoverage c = cov(one, BlockBounds{-104, -104, 0, 0}, m96);
        EXPECT(!c.valid);
        EXPECT_EQ(c.count, 0);
        const BedrockCoverage n = cov(one, BlockBounds{-104, -104, 0, 0}, mNo);
        EXPECT(n.valid);
        EXPECT_EQ(n.centerX, -104);
        // D=5 never applies 96, even when the caller passes the group flag.
        EXPECT(!mD5.pre12050HorizontalLimit);
        const BedrockCoverage d5 = cov(one, BlockBounds{64, 64, 0, 0}, mD5);
        EXPECT(d5.valid);
        EXPECT_EQ(d5.count, 1);
    }
    // Negative hut chunk: hut (-17,-17) -> chunk (-2,-2) -> NW centre (-25,-25).
    {
        const std::vector<BedrockHut> neg = {{-17, -17}};
        const BedrockCoverage c = cov(neg, BlockBounds{71, 71, -25, -25}, m96);
        EXPECT(c.valid);
        EXPECT_EQ(c.centerX, 71);
        EXPECT_EQ(c.centerZ, -25);
        const BedrockCoverage bad = cov(neg, BlockBounds{72, 72, -25, -25}, m96);
        EXPECT(!bad.valid);
        const BedrockCoverage n = cov(neg, BlockBounds{72, 72, -25, -25}, mNo);
        EXPECT(n.valid);
    }

    // ---- runSearch integration: 96 is wired for groups 7/8/9 at D>=6 --------
    // seed 12345, r=30000 (13,924 regions), 12 threads.
    struct Case {
        int id;
        int sim;
        int totalHuts;
        int centerX;
        int centerZ;
        int hutX;  // 0 => covered-hut row not asserted (D=6 case)
        int hutZ;
    };
    const Case cases[] = {
        {108, 8, 149, -17129, 12087, -17032, 12088},  // 1.18 D8: 96 active
        {108, 6, 149, -17120, 12080, 0, 0},           // 1.18 D6: 96 active
        {108, 5, 149, -4848, -29888, -4776, -29880},  // 1.18 D5: 96 inactive
        {107, 8, 99, -4633, -29849, -4536, -29848},   // 1.19 D8: 96 active
        {109, 8, 307, -28569, -11225, -28472, -11224}, // 1.16-1.17.41 D8: 96 active
        {104, 8, 99, -4896, -29888, -4776, -29880},   // 1.21.60-26.13: modern
        {106, 8, 99, -4896, -29888, -4776, -29880},   // mixed 1.20: modern (not modeled)
        {100, 8, 99, -4896, -29888, -4776, -29880},   // 26.60-26.71: modern
        {110, 8, 308, -30000, -8477, -29992, -8424},  // 1.14 legacy: 96 never active
    };
    int checked = 0;
    for (const Case& c : cases) {
        const SearchOutcome o = bedrockSearch(12345, c.id, 0, 0, 30000, c.sim, 12);
        EXPECT(o.error == SearchError::None);
        EXPECT(o.progress.completed);
        EXPECT_EQ(o.progress.totalRegions, 13924);
        EXPECT_EQ(o.progress.processedRegions, 13924);
        EXPECT_EQ(o.progress.hits, c.totalHuts);
        EXPECT_EQ(o.coverage.totalHuts, c.totalHuts);
        EXPECT(o.coverage.valid);
        EXPECT_EQ(o.coverage.count, 1);
        EXPECT_EQ(o.coverage.huts.size(), 1);
        EXPECT_EQ(o.coverage.centerX, c.centerX);
        EXPECT_EQ(o.coverage.centerZ, c.centerZ);
        if (c.hutX != 0 && o.coverage.huts.size() == 1) {
            const BedrockHut& h = o.coverage.huts[0];
            EXPECT_EQ(h.x, c.hutX);
            EXPECT_EQ(h.z, c.hutZ);
            const int nwx = floorDiv(h.x, 16) * 16 + 7;
            const int nwz = floorDiv(h.z, 16) * 16 + 7;
            const long long dx = (long long)c.centerX - nwx;
            const long long dz = (long long)c.centerZ - nwz;
            const long long d2 = dx * dx + dz * dz;
            const bool pre = (c.id == 107 || c.id == 108 || c.id == 109) && c.sim >= 6;
            if (pre) {
                // Chosen optimum sits exactly on the inclusive 96-block circle.
                EXPECT_EQ(d2, 96LL * 96LL);
            } else if (c.id == 110) {
                // Legacy 1.14 ignores 96 (and the D model): only the 24..54 shell applies.
                EXPECT(d2 <= 96LL * 96LL);
            }
        }
        ++checked;
    }
    EXPECT_EQ(checked, 9);

    // Direct comparisons proving the 96 wiring changes old groups, not modern.
    {
        const SearchOutcome d8 = bedrockSearch(12345, 108, 0, 0, 30000, 8, 12);
        const SearchOutcome d6 = bedrockSearch(12345, 108, 0, 0, 30000, 6, 12);
        const SearchOutcome d5 = bedrockSearch(12345, 108, 0, 0, 30000, 5, 12);
        EXPECT(d8.coverage.centerX != d5.coverage.centerX);
        EXPECT(d8.coverage.centerZ != d5.coverage.centerZ);
        EXPECT(d6.coverage.centerX != d5.coverage.centerX);
        EXPECT(d8.coverage.centerX != d6.coverage.centerX);
        EXPECT(d8.coverage.count == d5.coverage.count);
        EXPECT(d8.coverage.totalHuts == d5.coverage.totalHuts);
        // Modern / mixed groups keep the v0.3 answer (-4896,-29888).
        const SearchOutcome modern = bedrockSearch(12345, 104, 0, 0, 30000, 8, 12);
        const SearchOutcome mixed = bedrockSearch(12345, 106, 0, 0, 30000, 8, 12);
        EXPECT_EQ(modern.coverage.centerX, -4896);
        EXPECT_EQ(modern.coverage.centerZ, -29888);
        EXPECT_EQ(mixed.coverage.centerX, modern.coverage.centerX);
        EXPECT_EQ(mixed.coverage.centerZ, modern.coverage.centerZ);
        // 1.19 is affected; its old-inclusive result differs from modern 1.21.60.
        const SearchOutcome v119 = bedrockSearch(12345, 107, 0, 0, 30000, 8, 12);
        const SearchOutcome v116 = bedrockSearch(12345, 109, 0, 0, 30000, 8, 12);
        EXPECT(v119.coverage.centerX != modern.coverage.centerX ||
               v119.coverage.centerZ != modern.coverage.centerZ);
        EXPECT(v116.coverage.centerX != modern.coverage.centerX ||
               v116.coverage.centerZ != modern.coverage.centerZ);
        // Legacy 1.14: 24..54 shell and no 96 constraint.
        const SearchOutcome legacy = bedrockSearch(12345, 110, 0, 0, 30000, 8, 12);
        EXPECT(legacy.coverage.legacySpawn);
        EXPECT_EQ(legacy.coverage.outerRadius, 54);
        EXPECT_EQ(legacy.coverage.chunkTaxicabLimit, 0);
    }

    // ---- Java groups at a single region -------------------------------------
    // Native tier (ids 0..6) reports Y=-54 (26.4 id6 now native small-range exact).
    for (int id = 0; id <= 6; ++id) {
        const SearchOutcome o = searchAt(kKnownSeed, 15008, -2784, 0, -40, 1, id);
        EXPECT(o.error == SearchError::None);
        EXPECT(o.progress.completed);
        EXPECT_EQ(o.progress.totalRegions, 1);
        EXPECT_EQ(o.progress.processedRegions, 1);
        EXPECT_EQ(o.hits.size(), 1);
        if (o.hits.size() == 1) {
            EXPECT_EQ(o.hits[0].x, 15008);
            EXPECT_EQ(o.hits[0].z, -2784);
            EXPECT_EQ(o.hits[0].approxY, -54);
            if (id == 0) {  // native 26.3 exact small-range path: target is certified clean
                EXPECT_EQ(o.hits[0].earlyRiskFlags, 0u);
                EXPECT(!o.hits[0].hposRisk);
            }
        }
    }
}

void testLogBus() {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path dir = fs::temp_directory_path(ec) / "witchfinder_logbus_test";
    fs::remove_all(dir, ec);
    LogBus::shutdown();
    LogBus::clear();

    // An empty/unknown directory fails explicitly instead of pretending to log.
    EXPECT(!LogBus::init(fs::path()));
    EXPECT(!LogBus::lastError().empty());
    LogBus::info("off-before-init");
    EXPECT(LogBus::snapshot().empty());

    EXPECT(LogBus::init(dir));
    EXPECT(LogBus::mode() == LogMode::Off);
    LogBus::info("off-must-not-record");
    EXPECT(LogBus::snapshot().empty());

    EXPECT(LogBus::setMode(LogMode::Brief));
    const std::uint64_t rev0 = LogBus::revision();
    LogBus::debug("brief-debug-hidden");
    LogBus::info("brief-info-visible");
    LogBus::warning("brief-warn-visible");
    LogBus::error("brief-error-visible");
    auto snap = LogBus::snapshot();
    EXPECT_EQ(snap.size(), 3u);
    if (snap.size() == 3) {
        EXPECT(snap[0].text == "brief-info-visible");
        EXPECT(snap[1].level == LogLevel::Warning);
        EXPECT(snap[2].level == LogLevel::Error);
        EXPECT(!snap[0].time.empty());
    }
    EXPECT(LogBus::revision() > rev0);
    const fs::path file = LogBus::currentFile();
    EXPECT(fs::exists(file));
    {
        std::ifstream in(file, std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        EXPECT(text.find("brief-info-visible") != std::string::npos);
        EXPECT(text.find("brief-debug-hidden") == std::string::npos);
        EXPECT(text.find("[WARN]") != std::string::npos);
        EXPECT(text.find("[ERROR]") != std::string::npos);
    }

    EXPECT(LogBus::setMode(LogMode::Detailed));
    LogBus::debug("detailed-debug-visible");
    snap = LogBus::snapshot();
    EXPECT_EQ(snap.size(), 4u);
    {
        std::ifstream in(file, std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        EXPECT(text.find("detailed-debug-visible") != std::string::npos);
    }

    LogBus::clear();
    EXPECT(LogBus::snapshot().empty());
    EXPECT_EQ(LogBus::droppedCount(), 0u);
    for (int i = 0; i < static_cast<int>(LogBus::kMaxEntries) + 5; ++i)
        LogBus::info("cap-" + std::to_string(i));
    snap = LogBus::snapshot();
    EXPECT_EQ(snap.size(), LogBus::kMaxEntries);
    EXPECT_EQ(LogBus::droppedCount(), 5u);
    if (!snap.empty()) EXPECT(snap.front().text == "cap-5");

    LogBus::clear();
    EXPECT(LogBus::setMode(LogMode::Off));
    LogBus::info("after-off");
    EXPECT(LogBus::snapshot().empty());
    LogBus::shutdown();
    fs::remove_all(dir, ec);
}

// ---------------------------------------------------------------------------
// v0.5.14 CORE regressions (docs/bug-audit-v0.5.13-core.md, CORE-01..06)
// ---------------------------------------------------------------------------

std::uint64_t fnvHeights256(const int h[256]) {
    std::uint64_t x = 1469598103934665603ULL;
    for (int i = 0; i < 256; i++) {
        x ^= static_cast<std::uint32_t>(h[i]);
        x *= 1099511628211ULL;
    }
    return x;
}

// Independent 6x6 BiomeManager fuzzy-zoom reference (the corrected model from
// the audit): block x in [16cx,16cx+15] -> ax=x-2 -> quart px in
// [4cx-1,4cx+3] -> corner quart in [4cx-1,4cx+4], i.e. SIX columns/rows.
struct ZoomRefStats {
    int cells = 0;
    int sixthColumnOrRowCells = 0;
    int maxIx = 0;
    int maxIz = 0;
    int swampCells = 0;
};

std::uint64_t zoomRefLcg(std::uint64_t seed, std::uint64_t value) {
    return seed * (seed * 6364136223846793005ULL + 1442695040888963407ULL) + value;
}

double zoomRefFiddle(std::uint64_t rval) {
    const double u = static_cast<double>((rval >> 24) & 1023ULL) / 1024.0;
    return (u - 0.5) * 0.9;
}

int zoomRefFloorDiv4(int v) { return v >= 0 ? v / 4 : -(((-v) + 3) / 4); }

double zoomRefDistance(std::uint64_t zoomSeed, int cx, int cy, int cz,
                       double dx, double dy, double dz) {
    std::uint64_t r = zoomRefLcg(
        zoomSeed, static_cast<std::uint64_t>(static_cast<std::int64_t>(cx)));
    r = zoomRefLcg(r, static_cast<std::uint64_t>(static_cast<std::int64_t>(cy)));
    r = zoomRefLcg(r, static_cast<std::uint64_t>(static_cast<std::int64_t>(cz)));
    r = zoomRefLcg(r, static_cast<std::uint64_t>(static_cast<std::int64_t>(cx)));
    r = zoomRefLcg(r, static_cast<std::uint64_t>(static_cast<std::int64_t>(cy)));
    r = zoomRefLcg(r, static_cast<std::uint64_t>(static_cast<std::int64_t>(cz)));
    const double fx = zoomRefFiddle(r);
    r = zoomRefLcg(r, zoomSeed);
    const double fy = zoomRefFiddle(r);
    r = zoomRefLcg(r, zoomSeed);
    const double fz = zoomRefFiddle(r);
    const double ax = dx + fx, ay = dy + fy, az = dz + fz;
    return az * az + ay * ay + ax * ax;
}

void zoomRefMask(int chunkX, int chunkZ, std::uint8_t out[256], ZoomRefStats& stats) {
    const int qx0 = 4 * chunkX - 1;
    const int qz0 = 4 * chunkZ - 1;
    int qb[6][6][2];
    for (int iz = 0; iz < 6; ++iz)
        for (int ix = 0; ix < 6; ++ix)
            for (int qy = 0; qy < 2; ++qy)
                qb[ix][iz][qy] = gate263_biome_at(qx0 + ix, 15 + qy, qz0 + iz);
    const std::uint64_t zoomSeed = java263_obfuscate_seed(gate263_world_seed());
    for (int lz = 0; lz < 16; ++lz) {
        for (int lx = 0; lx < 16; ++lx) {
            const int ax = chunkX * 16 + lx - 2;
            const int az = chunkZ * 16 + lz - 2;
            const int px = zoomRefFloorDiv4(ax);
            const int pz = zoomRefFloorDiv4(az);
            const double fx = static_cast<double>(ax - px * 4) / 4.0;
            const double fz = static_cast<double>(az - pz * 4) / 4.0;
            double best = 1e300;
            int bi = 0;
            for (int i = 0; i < 8; ++i) {
                const int xEven = (i & 4) == 0;
                const int yEven = (i & 2) == 0;
                const int zEven = (i & 1) == 0;
                const double d = zoomRefDistance(
                    zoomSeed, px + (xEven ? 0 : 1), 15 + (yEven ? 0 : 1),
                    pz + (zEven ? 0 : 1), xEven ? fx : fx - 1.0,
                    yEven ? 0.0 : -1.0, zEven ? fz : fz - 1.0);
                if (d < best) { best = d; bi = i; }
            }
            const int ix = px + ((bi & 4) ? 1 : 0) - qx0;
            const int iz = pz + ((bi & 1) ? 1 : 0) - qz0;
            const int qy = (bi & 2) ? 1 : 0;
            if (ix < 0 || ix > 5 || iz < 0 || iz > 5) {
                out[lx + lz * 16] = 2;  // sentinel: reference table too small
                continue;
            }
            ++stats.cells;
            if (ix == 5 || iz == 5) ++stats.sixthColumnOrRowCells;
            if (ix > stats.maxIx) stats.maxIx = ix;
            if (iz > stats.maxIz) stats.maxIz = iz;
            const std::uint8_t swamp = qb[ix][iz][qy] == 6 ? 1 : 0;
            stats.swampCells += swamp;
            out[lx + lz * 16] = swamp;
        }
    }
}

// CORE-01: the 5x5 corner table read past its end and mis-computed y=62 swamp
// masks.  Compare the production mask against an independent 6x6 reference
// over the audit's 81x81 chunk window and pin the aggregate oracle values.
void testCore01Zoom6x6() {
    const int previousTree = gate263_tree_version();
    gate263_set_tree_version(GATE263_TREE_263);
    gate263_init(static_cast<std::uint64_t>(kKnownSeed));

    const int side = 81;
    std::uint64_t maskedCells = 0;
    std::uint64_t diffCells = 0;
    int refCells = 0;
    int sixthCells = 0;
    int maxIx = 0, maxIz = 0;
    long long totalSwamp = 0;
    int chunksWithSwamp = 0;
    for (int dz = -40; dz <= 40; ++dz) {
        for (int dx = -40; dx <= 40; ++dx) {
            const int cx = 938 + dx, cz = -174 + dz;
            std::uint8_t got[256];
            std::uint8_t want[256];
            java263_zoom_swamp_mask(cx, cz, got);
            ZoomRefStats stats;
            zoomRefMask(cx, cz, want, stats);
            refCells += stats.cells;
            sixthCells += stats.sixthColumnOrRowCells;
            maxIx = std::max(maxIx, stats.maxIx);
            maxIz = std::max(maxIz, stats.maxIz);
            int chunkSwamp = 0;
            for (int i = 0; i < 256; ++i) {
                ++maskedCells;
                if (got[i] != want[i]) ++diffCells;
                chunkSwamp += got[i];
            }
            totalSwamp += chunkSwamp;
            if (chunkSwamp > 0) ++chunksWithSwamp;
        }
    }
    EXPECT_EQ(refCells, side * side * 256);
    EXPECT_EQ(maskedCells, static_cast<std::uint64_t>(side * side * 256));
    EXPECT_EQ(diffCells, 0u);
    EXPECT_EQ(maxIx, 5);
    EXPECT_EQ(maxIz, 5);
    EXPECT_EQ(sixthCells, 32175);       // cells selecting corner index 4cx+4 / 4cz+4
    EXPECT_EQ(totalSwamp, 1026962LL);   // 6x6 reference swamp cells in the window
    EXPECT_EQ(chunksWithSwamp, 4311);

    // Anchor: this chunk was 249/256 swamp under the 5x5 table and is 256/256
    // (all swamp) under the correct 6x6 table.
    std::uint8_t m[256];
    java263_zoom_swamp_mask(908, -214, m);
    int swamp = 0;
    for (int i = 0; i < 256; ++i) swamp += m[i];
    EXPECT_EQ(swamp, 256);

    gate263_set_tree_version(previousTree);
    gate263_init(static_cast<std::uint64_t>(kKnownSeed));
    std::printf("CORE-01 zoom 81x81: chunks=%d cells=%llu diff=0 maxIdx=(%d,%d) "
                "sixthIndexCells=%d swampCells=%lld chunksWithSwamp=%d chunk908,-214=%d\n",
                side * side, static_cast<unsigned long long>(maskedCells), maxIx, maxIz,
                sixthCells, totalSwamp, chunksWithSwamp, swamp);
}

// CORE-01 height regression: the 6x6 mask changes 4 of the 81x81 chunk
// heightmaps (the target oracle chunk is unchanged).  Hash all five chunks and
// pin the affected columns; old->new column deltas are in the comments.
void testCore01HeightRegression() {
    const int previousTree = gate263_tree_version();
    gate263_set_tree_version(GATE263_TREE_263);
    gate263_init(static_cast<std::uint64_t>(kKnownSeed));
    java263_ctx* ctx = java263_ctx_create(static_cast<std::uint64_t>(kKnownSeed));
    EXPECT(ctx != nullptr);
    if (!ctx) {
        gate263_set_tree_version(previousTree);
        return;
    }
    int h[256];

    // Target oracle chunk: 256-height FNV stays bca49f70b85c4815 (probe
    // selftest / tick-frozen oracle); its mask has no index-5 selections.
    java263_eval_chunk(ctx, 938, -174, 1, h);
    EXPECT_EQ(fnvHeights256(h), 0xbca49f70b85c4815ULL);
    EXPECT_EQ(h[0], -54);
    EXPECT_EQ(h[240], 63);

    // 903,-163: (15,5) 62 -> 63
    java263_eval_chunk(ctx, 903, -163, 1, h);
    EXPECT_EQ(fnvHeights256(h), 0xd01cec60ccbd933dULL);
    EXPECT_EQ(h[15 + 5 * 16], 63);
    // 941,-152: (0,3) 62 -> 63
    java263_eval_chunk(ctx, 941, -152, 1, h);
    EXPECT_EQ(fnvHeights256(h), 0x66e2ae37d704d6c3ULL);
    EXPECT_EQ(h[0 + 3 * 16], 63);
    // 961,-194: (14,7) and (14,8) 62 -> 63
    java263_eval_chunk(ctx, 961, -194, 1, h);
    EXPECT_EQ(fnvHeights256(h), 0xddecf3a010b8a360ULL);
    EXPECT_EQ(h[14 + 7 * 16], 63);
    EXPECT_EQ(h[14 + 8 * 16], 63);
    // 961,-201: (7,0) 63 -> 62 (neighbour-boundary fluid-flow effect)
    java263_eval_chunk(ctx, 961, -201, 1, h);
    EXPECT_EQ(fnvHeights256(h), 0xdf7c6f76ca034314ULL);
    EXPECT_EQ(h[7 + 0 * 16], 62);

    java263_ctx_destroy(ctx);
    gate263_set_tree_version(previousTree);
    gate263_init(static_cast<std::uint64_t>(kKnownSeed));
    std::printf("CORE-01 heights: target fnv=bca49f70b85c4815; 4 fixed chunk hashes "
                "d01cec60ccbd933d/66e2ae37d704d6c3/ddecf3a010b8a360/df7c6f76ca034314; "
                "columns (15,5)=63 (0,3)=63 (14,7)=63 (14,8)=63 (7,0)=62\n");
}

// ---------------------------------------------------------------------------
// B-001c: Amplified (worldType=3) = 26.3 DEFAULT climate/biome/RTree gate +
// overworld_amplified offset/factor/jaggedness splines and slideOverworld(true)
// (top gradient 304..320, bottomTarget 0.4) through PSL/final/baseheight/HPos.
//
// Oracle: real 26.3 server on seed -143551518615525778, level-type
// minecraft:amplified + terrainonly datapack (no features/structures);
// world_amp_terrain MOTION_BLOCKING_NO_LEAVES heightmaps decoded as world Y
// (value - 64).  Fixed FNV-1a hashes / column values below are from that
// oracle; raw data in _scratch/runs/20261227-amplified/amp_oracle_heightmaps.json.
// ---------------------------------------------------------------------------
void testWorldTypeAmplified() {
    const std::uint64_t seed = static_cast<std::uint64_t>(kKnownSeed);
    const int previousTree = gate263_tree_version();
    const int previousWorldType = gate263_world_type();

    EXPECT_EQ(static_cast<int>(WorldGenType::Amplified), 3);
    EXPECT(worldGenTypeFromInt(3) == WorldGenType::Amplified);

    // d263: 0..3 accepted; invalid falls back to Default.
    for (int wt = 0; wt <= 3; ++wt) {
        d263_set_world_type(wt);
        EXPECT_EQ(d263_world_type(), wt);
    }
    d263_set_world_type(4);
    EXPECT_EQ(d263_world_type(), 0);
    d263_set_world_type(-1);
    EXPECT_EQ(d263_world_type(), 0);

    // gate263 mapping: amplified -> d263 3; single -> d263 0; large -> d263 1.
    gate263_set_tree_version(GATE263_TREE_263);
    gate263_set_world_type(3);
    EXPECT_EQ(gate263_world_type(), 3);
    EXPECT_EQ(d263_world_type(), 3);
    gate263_init(seed);
    EXPECT_EQ(gate263_world_type(), 3);
    EXPECT_EQ(d263_world_type(), 3);
    gate263_set_world_type(2);
    EXPECT_EQ(gate263_world_type(), 2);
    EXPECT_EQ(d263_world_type(), 0);
    gate263_set_world_type(1);
    EXPECT_EQ(d263_world_type(), 1);
    gate263_set_world_type(0);
    EXPECT_EQ(d263_world_type(), 0);

    // ---- climate noises equal Default; depth follows amplified offset --------
    const int pts[][2] = {{15008, -2784}, {2, 9}, {-3328, -2235}, {107, 259}, {80008, 80008}};
    struct Clim5 { float t, v, c, e, r; };
    auto readClim = [&](int bx, int bz) {
        Clim5 x{d263_temperature_get(bx, 64, bz), d263_vegetation_get(bx, 64, bz),
                d263_continents_get(bx, 64, bz), d263_erosion_get(bx, 64, bz),
                d263_ridges_get(bx, 64, bz)};
        return x;
    };
    gate263_set_world_type(0);
    gate263_init(seed);
    Clim5 defClim[5];
    for (int i = 0; i < 5; ++i) defClim[i] = readClim(pts[i][0], pts[i][1]);
    const int gateQ[][3] = {{0, 0, 0}, {2, 9, 30}, {3752, 16, -696}, {107, 20, 259}};
    int defBiome[4], defSwamp[4];
    int64_t defNp[4][6];
    for (int i = 0; i < 4; ++i) {
        gate263_climate(gateQ[i][0], gateQ[i][1], gateQ[i][2], defNp[i]);
        defSwamp[i] = gate263_bool_is_swamp(defNp[i]);
        defBiome[i] = gate263_biome_at(gateQ[i][0], gateQ[i][1], gateQ[i][2]);
    }
    const int64_t zeroNp[6] = {0, 0, 0, 0, 0, 0};
    const int defZeroSwamp = gate263_bool_is_swamp(zeroNp);
    const int preQ[][2] = {{0, 0}, {2, 9}, {3752, -696}};

    gate263_set_world_type(3);
    gate263_init(seed);
    for (int i = 0; i < 5; ++i) {
        Clim5 a = readClim(pts[i][0], pts[i][1]);
        EXPECT(a.t == defClim[i].t);
        EXPECT(a.v == defClim[i].v);
        EXPECT(a.c == defClim[i].c);
        EXPECT(a.e == defClim[i].e);
        EXPECT(a.r == defClim[i].r);
    }
    // 26.3 noise_settings/amplified.json: temperature/vegetation/continents/
    // erosion/ridges = overworld/* (default), but depth = overworld_amplified/
    // depth = offsetToDepth(amplified offset).  So the 6-param Climate.Sampler
    // matches Default on 5 values and follows the AMPLIFIED offset for depth;
    // the RTree winner/gate can therefore differ from Default via depth only.
    bool sawNonSwampBiome = false;
    int diffDepth = 0, diffBiome = 0;
    for (int i = 0; i < 4; ++i) {
        int64_t np[6];
        gate263_climate(gateQ[i][0], gateQ[i][1], gateQ[i][2], np);
        for (int k = 0; k < 4; ++k) EXPECT_EQ(np[k], defNp[i][k]);
        EXPECT_EQ(np[5], defNp[i][5]);
        const int64_t depthQ = static_cast<int64_t>(
            d263_depth_get(gateQ[i][0] * 4, gateQ[i][1] * 4, gateQ[i][2] * 4) * 10000.0f);
        EXPECT_EQ(np[4], depthQ);
        if (np[4] != defNp[i][4]) ++diffDepth;
        // Pure RTree(np) lookup: identical on the same np; no single bypass.
        EXPECT_EQ(gate263_bool_is_swamp(np), defSwamp[i]);
        const int b = gate263_biome_at(gateQ[i][0], gateQ[i][1], gateQ[i][2]);
        if (b != 6) sawNonSwampBiome = true;
        if (b != defBiome[i]) ++diffBiome;
    }
    EXPECT(diffDepth > 0);     // amplified depth is really used by the sampler
    EXPECT(sawNonSwampBiome);  // amplified must NOT force-swamp the biome gate
    EXPECT_EQ(gate263_bool_is_swamp(zeroNp), defZeroSwamp);
    // precheck == real any-quartY swamp scan; gate == RTree(np at qy=start_y>>2);
    // block wrappers match their quart-coordinate forms.
    for (int i = 0; i < 3; ++i) {
        int anySwamp = 0;
        for (int qy = -17; qy <= 80; ++qy) {
            if (gate263_biome_at(preQ[i][0], qy, preQ[i][1]) == 6) { anySwamp = 1; break; }
        }
        EXPECT_EQ(gate263_precheck(preQ[i][0], preQ[i][1]), anySwamp);
        int64_t gnp[6];
        gate263_climate(preQ[i][0], 95 >> 2, preQ[i][1], gnp);
        EXPECT_EQ(gate263_gate(95, preQ[i][0], preQ[i][1]), gate263_bool_is_swamp(gnp));
        EXPECT_EQ(gate263_gate_at_block(95, preQ[i][0] * 4, preQ[i][1] * 4),
                  gate263_gate(95, preQ[i][0], preQ[i][1]));
    }
    std::printf("B-001c gate: climate t/v/c/e/r == default; depth differs in %d/4 "
                "(amplified offset), biome_at differs in %d/4; zero-np swamp=%d (no bypass)\n",
                diffDepth, diffBiome, defZeroSwamp);

    // ---- amplified splines / slide (PSL, final, sloped_cheese) differ ----
    struct Terr { float off, fac, jag, psl, sloped, fin; };
    auto readTerr = [&](int bx, int by, int bz) {
        Terr t{d263_offset_get(bx, by, bz), d263_factor_get(bx, by, bz),
               d263_jaggedness_get(bx, by, bz), d263_psl_get(bx, bz),
               d263_sloped_cheese_get(bx, by, bz), d263_final_get(bx, by, bz)};
        return t;
    };
    const int tpts[][3] = {{15008, 64, -2784}, {2, 64, 9}, {-3328, 64, -2235}, {107, 64, 259}};
    gate263_set_world_type(0);
    gate263_init(seed);
    Terr defT[4];
    for (int i = 0; i < 4; ++i) defT[i] = readTerr(tpts[i][0], tpts[i][1], tpts[i][2]);
    const int defBase0 = gate263_baseheight(15008, -2784);

    gate263_set_world_type(3);
    gate263_init(seed);
    int diffOff = 0, diffFac = 0, diffJag = 0, diffPsl = 0, diffSloped = 0, diffFin = 0;
    for (int i = 0; i < 4; ++i) {
        Terr a = readTerr(tpts[i][0], tpts[i][1], tpts[i][2]);
        if (a.off != defT[i].off) ++diffOff;
        if (a.fac != defT[i].fac) ++diffFac;
        if (a.jag != defT[i].jag) ++diffJag;
        if (a.psl != defT[i].psl) ++diffPsl;
        if (a.sloped != defT[i].sloped) ++diffSloped;
        if (a.fin != defT[i].fin) ++diffFin;
    }
    EXPECT(diffOff > 0);
    EXPECT(diffFac > 0);
    EXPECT(diffPsl > 0);
    EXPECT(diffSloped > 0);
    EXPECT(diffFin > 0);
    // Direct amplified-table check at a synthetic NoisePoint where all three
    // splines differ from Default (float32 reference eval of the same JSON;
    // p.normalized_weirdness = lysh_normalized_weirdness(w)).
    {
        lysh_noise_point p;
        p.continentalness = 0.352400154f;
        p.erosion = -0.892014205f;
        p.weirdness = 0.799066007f;
        p.normalized_weirdness = lysh_normalized_weirdness(p.weirdness);
        EXPECT(std::fabs(p.normalized_weirdness - 0.602802038f) < 1e-7f);
        float ao = 0.0f, af = 0.0f, aj = 0.0f;
        lysh_terrain_splines_263_amplified(&p, &ao, &af, &aj);
        EXPECT(std::fabs(ao - 2.1022079f) < 1e-5f);
        EXPECT(std::fabs(af - 0.605005205f) < 1e-5f);
        EXPECT(std::fabs(aj - 0.232805178f) < 1e-5f);
        EXPECT(std::fabs(lysh_spline_apply(0, &p) - 1.03837883f) < 1e-5f);
        EXPECT(std::fabs(lysh_spline_apply(74, &p) - 4.69000006f) < 1e-5f);
        EXPECT(std::fabs(lysh_spline_apply(103, &p) - 0.116402589f) < 1e-5f);
        EXPECT(ao != lysh_spline_apply(0, &p));
        EXPECT(af != lysh_spline_apply(74, &p));
        EXPECT(aj != lysh_spline_apply(103, &p));
    }
    const int ampBase0 = gate263_baseheight(15008, -2784);
    EXPECT(ampBase0 != defBase0);
    std::printf("B-001c splines: diff off/fac/jag/psl/sloped/final=%d/%d/%d/%d/%d/%d of 4; "
                "baseheight(15008,-2784) default=%d amplified=%d\n",
                diffOff, diffFac, diffJag, diffPsl, diffSloped, diffFin, defBase0, ampBase0);

    // ---- 26.3 real amplified oracle: full 16x16 heightmaps ----
    gate263_set_world_type(3);
    gate263_init(seed);
    java263_ctx* actx = java263_ctx_create(seed);
    EXPECT(actx != nullptr);
    if (actx) {
        EXPECT_EQ(gate263_world_type(), 3);
        EXPECT_EQ(d263_world_type(), 3);
        struct OH { int cx, cz; unsigned long long fnv; int h0, h240; };
        const OH oh[] = {
            {938, -174, 0x64b593b7ccc6765eULL, 97, 107},
            {2, 9, 0x20c2b7a7f4b55b8aULL, 122, 113},
            {-3328, -2235, 0x47f1fbe93e5b1b09ULL, 138, 185},
            {107, 259, 0x9526367a6ee16958ULL, 137, 63},
            {0, 0, 0x02146eff237f6883ULL, 63, 63},
        };
        int h[256];
        for (const OH& o : oh) {
            java263_eval_chunk(actx, o.cx, o.cz, 1, h);
            EXPECT_EQ(fnvHeights256(h), o.fnv);
            EXPECT_EQ(h[0], o.h0);
            EXPECT_EQ(h[240], o.h240);
        }
        // HPos over the known default hit BB: amplified terrain there is ~108.
        java263_eval_chunk_footprint(actx, 938, -174, 1, h);
        const int ampHpos = java263_mean_height(h, 15008, -2784, 15016, -2778);
        EXPECT_EQ(ampHpos, 107);
        std::printf("B-001c oracle: amplified heightmaps 938,-174 fnv=64b593b7ccc6765e "
                    "(h[0]=97 h[240]=107) / 2,9 fnv=20c2b7a7f4b55b8a / -3328,-2235 "
                    "fnv=47f1fbe93e5b1b09 / 107,259 fnv=9526367a6ee16958; "
                    "amplified HPos(938,-174)=%d (default -54); baseheight=%d start_y=%d\n",
                    ampHpos, ampBase0, gate263_start_y(15008, -2784));

        // 13 real 26.3 amplified swamp huts (world_amp_real, structures on;
        // starts read from NBT): expected HPos + BB origin/width.  Every one
        // must match gate263_start_y/gate + amplified terrain HPos.
        struct RH { int cx, cz, hpos; bool wide; };
        const RH rh[] = {
            {-3326, -2235, 121, false}, {-784240, 854357, 63, false},
            {-853420, -1369459, 80, true}, {-1171312, -1137883, 113, true},
            {-1172276, 390280, 67, true}, {-1695826, 1270252, 63, false},
            {478287, -1681613, 63, true}, {515500, 1079060, 110, false},
            {750532, -42620, 137, true}, {908439, -1128692, 98, false},
            {938, -174, 107, true}, {107, 260, 65, true},
            {1824390, -784960, 63, false},
        };
        int realMatches = 0;
        for (const RH& r : rh) {
            const java263::HutPrediction hp =
                java263::predictSwampHutWithContext(seed, r.cx, r.cz, 0, actx);
            EXPECT(hp.gate_ok);
            EXPECT_EQ(hp.hpos, r.hpos);
            EXPECT_EQ(hp.x0, r.cx * 16);
            EXPECT_EQ(hp.z0, r.cz * 16);
            EXPECT(hp.wide_x == r.wide);
            if (hp.gate_ok && hp.hpos == r.hpos) ++realMatches;
        }
        EXPECT_EQ(realMatches, 13);
        std::printf("B-001c real amplified huts: %d/13 HPos+BB-origin+wide match "
                    "(HPos 63,63,63,63,65,67,80,98,107,110,113,121,137)\n", realMatches);

        // 15/15 oracle-confirmed "lowest amplified candidates" (forceloaded in
        // world_amp_real): each chunk really holds a swamp_hut with HPos=63,
        // and the 8 gate-failing negative controls hold none (real: 0 huts).
        struct RC { int cx, cz; bool wide; };
        const RC rc[] = {
            {-8191, -1664, false}, {-8169, 6228, true}, {-8157, 4832, false},
            {-8149, 1590, false}, {-8144, 1641, false}, {-8144, 1678, true},
            {-8139, -1660, false}, {-8138, 6156, false}, {-8116, 3521, false},
            {-8115, -1468, false}, {-8113, -4083, true}, {-8106, 4774, false},
            {-8095, 1551, false}, {-8082, 7734, false}, {-8081, -1462, true},
        };
        int real15 = 0;
        for (const RC& r : rc) {
            const java263::HutPrediction hp =
                java263::predictSwampHutWithContext(seed, r.cx, r.cz, 0, actx);
            EXPECT(hp.gate_ok);
            EXPECT_EQ(hp.hpos, 63);
            EXPECT(hp.wide_x == r.wide);
            if (hp.gate_ok && hp.hpos == 63) ++real15;
        }
        EXPECT_EQ(real15, 15);
        struct NC { int cx, cz, start_y; };
        const NC nc[] = {{6792, -6781, 35}, {521, -4981, 48}, {4356, 4576, 53},
                         {15, -287, 54}, {-3064, -850, 59}, {2154, 2959, 61},
                         {5866, 1486, 61}, {-8192, -7407, 62}};
        int negOk = 0;
        for (const NC& n : nc) {
            EXPECT_EQ(gate263_start_y(n.cx * 16 + 8, n.cz * 16 + 8), n.start_y);
            EXPECT_EQ(gate263_gate(n.start_y, 4 * n.cx + 2, 4 * n.cz + 2), 0);
            const java263::HutPrediction hp =
                java263::predictSwampHutWithContext(seed, n.cx, n.cz, 0, actx);
            EXPECT(!hp.gate_ok);
            if (!hp.gate_ok) ++negOk;
        }
        EXPECT_EQ(negOk, 8);
        std::printf("B-001c oracle candidates: 15/15 lowest real swamp_hut HPos=63 "
                    "+ wide match; 8/8 gate-fail negative controls no hut\n");
        java263_ctx_destroy(actx);
    }

    // ---- real 26.3 default & LargeBiomes swamp-hut HPos (oracle hits) --------
    // world_default_real 13 hits + world_large_real 5 hits (NBT starts): for each
    // real BB, our terrain-only footprint heights averaged over the real BB must
    // equal the reported HPos, and gate263_start_y/gate must pass.  Default hits
    // are the known low-Y points; LargeBiomes hits are the 5 located large huts.
    {
        struct RHit { int wt, cx, cz, hpos, x0, z0, x1, z1; };
        const RHit rh2[] = {
            {0, -1695826, 1270252, -46, -27133216, 20324032, -27133210, 20324040},
            {0, -1172276, 390280, -43, -18756416, 6244480, -18756408, 6244486},
            {0, -1171312, -1137883, -54, -18740992, -18206128, -18740984, -18206122},
            {0, -853420, -1369459, -53, -13654720, -21911344, -13654712, -21911338},
            {0, -784240, 854357, -43, -12547840, 13669712, -12547834, 13669720},
            {0, -3326, -2235, 67, -53216, -35760, -53210, -35752},
            {0, 107, 260, 65, 1712, 4160, 1720, 4166},
            {0, 938, -174, -54, 15008, -2784, 15016, -2778},
            {0, 478287, -1681613, -43, 7652592, -26905808, 7652600, -26905802},
            {0, 515500, 1079060, -44, 8248000, 17264960, 8248006, 17264968},
            {0, 750532, -42620, -47, 12008512, -681920, 12008520, -681914},
            {0, 908439, -1128692, -47, 14535024, -18059072, 14535030, -18059064},
            {0, 1824390, -784960, -53, 29190240, -12559360, 29190246, -12559352},
            {1, -10156, 7406, 69, -162496, 118496, -162488, 118502},
            {1, -2838, -1994, 64, -45408, -31904, -45400, -31898},
            {1, 372, -106, 77, 5952, -1696, 5958, -1688},
            {1, 1220, -462, 69, 19520, -7392, 19528, -7386},
            {1, 4439, 5571, 64, 71024, 89136, 71030, 89144},
        };
        int okDef = 0, okLarge = 0, nDef = 0, nLarge = 0;
        for (int wt = 0; wt <= 1; ++wt) {
            gate263_set_tree_version(GATE263_TREE_263);
            gate263_set_world_type(wt);
            gate263_init(seed);
            java263_ctx* rctx = java263_ctx_create(seed);
            EXPECT(rctx != nullptr);
            if (!rctx) continue;
            int h[256];
            for (const RHit& r : rh2) {
                if (r.wt != wt) continue;
                java263_eval_chunk_footprint(rctx, r.cx, r.cz, 1, h);
                const int hp = java263_mean_height(h, r.x0, r.z0, r.x1, r.z1);
                EXPECT_EQ(hp, r.hpos);
                const int sy = gate263_start_y(r.cx * 16 + 8, r.cz * 16 + 8);
                EXPECT_EQ(gate263_gate(sy, 4 * r.cx + 2, 4 * r.cz + 2), 1);
                if (wt == 0) { ++nDef; if (hp == r.hpos) ++okDef; }
                else { ++nLarge; if (hp == r.hpos) ++okLarge; }
            }
            java263_ctx_destroy(rctx);
        }
        EXPECT_EQ(okDef, 13);
        EXPECT_EQ(okLarge, 5);
        std::printf("B-001c real HPos: default %d/%d + LargeBiomes %d/%d BB-mean+gate "
                    "match (large: 64,64,69,69,77)\n", okDef, nDef, okLarge, nLarge);
    }

    // ---- CPU exact search accepts Amplified, restores previous world type ----
    gate263_set_tree_version(GATE263_TREE_263);
    gate263_set_world_type(static_cast<int>(WorldGenType::LargeBiomes));
    gate263_init(seed);
    const auto defRes = java263::searchSwampHutExactVersion(
        seed, 15008 - 2048, 15008 + 2048, -2784 - 2048, -2784 + 2048, -40, 6, false, -64, 0,
        nullptr, {}, nullptr, WorldGenType::Default);
    EXPECT_EQ(gate263_world_type(), 1);
    EXPECT_EQ(gate263_tree_version(), GATE263_TREE_263);
    const auto ampRes = java263::searchSwampHutExactVersion(
        seed, 15008 - 2048, 15008 + 2048, -2784 - 2048, -2784 + 2048, -40, 6, false, -64, 0,
        nullptr, {}, nullptr, WorldGenType::Amplified);
    EXPECT_EQ(gate263_world_type(), 1);  // restored to previous LargeBiomes
    EXPECT_EQ(gate263_tree_version(), GATE263_TREE_263);
    EXPECT_EQ(d263_world_type(), 1);
    EXPECT_EQ(ampRes.processed, ampRes.total);
    EXPECT(!ampRes.cancelled);
    bool defHasKnown = false, ampHasKnownChunk = false;
    for (const auto& h : defRes.hits)
        if (h.x0 == 15008 && h.z0 == -2784 && h.hpos == -54) defHasKnown = true;
    for (const auto& h : ampRes.hits) {
        EXPECT(h.gate_ok);
        EXPECT(h.hpos >= -64 && h.hpos <= -40);
        if (h.x0 == 15008 && h.z0 == -2784) ampHasKnownChunk = true;
    }
    EXPECT(defHasKnown);
    EXPECT(!ampHasKnownChunk);  // amplified HPos at the default hit chunk is 107
    std::printf("B-001c search half=2048 default: hits=%zu gatePasses=%lld | amplified: "
                "hits=%zu gatePasses=%lld (default hit chunk absent in amplified)\n",
                defRes.hits.size(), static_cast<long long>(defRes.gatePasses),
                ampRes.hits.size(), static_cast<long long>(ampRes.gatePasses));

    // ---- fast tier: runs with amplified terrain, not single bypass -------------
    gate263_set_tree_version(GATE263_TREE_263);
    gate263_set_world_type(2);  // SingleSwamp as the pre-set value to restore
    gate263_init(seed);
    const auto ampFast = java263::searchSwampHutExactVersion(
        seed, 15008 - 256, 15008 + 256, -2784 - 256, -2784 + 256, -40, 6, false, -64, 2,
        nullptr, {}, nullptr, WorldGenType::Amplified);
    EXPECT_EQ(gate263_world_type(), 2);
    EXPECT_EQ(gate263_tree_version(), GATE263_TREE_263);
    EXPECT_EQ(d263_world_type(), 0);  // mapped from restored SingleSwamp
    EXPECT_EQ(ampFast.processed, ampFast.total);
    EXPECT(!ampFast.cancelled);
    EXPECT(ampFast.candidates >= 1);
    for (const auto& h : ampFast.hits) {
        EXPECT(h.gate_ok);
        EXPECT(h.hpos >= -64 && h.hpos <= -40);
        EXPECT(!(h.x0 == 15008 && h.z0 == -2784));
    }

    // ---- app-level runSearch worldType=3 (26.3) at maxY 63/70 ------------------
    // centre = first lowest-15 amplified gate-passing chunk (-8191,-1664),
    // origin (-131056,-26624) / chunk centre (-131048,-26616).  Real amplified
    // huts at HPos=63 exist (world_amp_real); these candidates are terrain-only
    // predictions (no early structures).  radius 4096: 5 hits at maxY=63
    // (exhaustive) / 8 at maxY=70 (fast).  radius 16384 at maxY=70: 28 hits,
    // fast == exhaustive (verified; at maxY=80 fast drops 1 of 37: lossy).
    {
        struct HKey {
            int y, x, z;
            bool operator==(const HKey& o) const { return y == o.y && x == o.x && z == o.z; }
        };
        auto keyLess = [](const HKey& a, const HKey& b) {
            if (a.y != b.y) return a.y < b.y;
            if (a.x != b.x) return a.x < b.x;
            return a.z < b.z;
        };
        auto hitKeys = [&](const SearchOutcome& o) {
            std::vector<HKey> v;
            for (const SearchHit& h : o.hits) v.push_back(HKey{h.approxY, h.x, h.z});
            std::sort(v.begin(), v.end(), keyLess);
            return v;
        };
        SearchConfig cfg = defaultSearchConfig();
        cfg.seed = kKnownSeed;
        cfg.platform = Platform::Java;
        cfg.versionId = 0;  // 26.3 oracle version
        cfg.worldType = WorldGenType::Amplified;
        cfg.centerX = -131056 + 8;
        cfg.centerZ = -26624 + 8;
        cfg.radius = 4096;
        cfg.lowYMin = -64;
        cfg.threads = 0;  // auto
        cfg.gpuAccel = false;
        cfg.maxResults = 100;
        cfg.javaSearchMode = 1;
        cfg.lowYThreshold = 63;
        const SearchOutcome ex63 = runSearch(cfg);
        EXPECT(ex63.error == SearchError::None);
        EXPECT(ex63.progress.completed);
        EXPECT(!ex63.usedGpu);
        EXPECT_EQ(ex63.hits.size(), 5u);
        const auto ex63k = hitKeys(ex63);
        EXPECT(std::binary_search(ex63k.begin(), ex63k.end(), HKey{63, -131056, -26624}, keyLess));

        cfg.javaSearchMode = 0;
        cfg.lowYThreshold = 70;
        const SearchOutcome fa70 = runSearch(cfg);
        EXPECT(fa70.error == SearchError::None);
        EXPECT(fa70.progress.completed);
        EXPECT(!fa70.usedGpu);
        EXPECT_EQ(fa70.hits.size(), 8u);
        const auto fa70k = hitKeys(fa70);
        EXPECT(std::binary_search(fa70k.begin(), fa70k.end(), HKey{63, -131056, -26624}, keyLess));

        cfg.radius = 16384;
        cfg.javaSearchMode = 1;
        cfg.lowYThreshold = 70;
        const SearchOutcome ex70big = runSearch(cfg);
        cfg.javaSearchMode = 0;
        const SearchOutcome fa70big = runSearch(cfg);
        EXPECT(ex70big.error == SearchError::None && fa70big.error == SearchError::None);
        EXPECT_EQ(ex70big.hits.size(), 28u);
        EXPECT_EQ(fa70big.hits.size(), 28u);
        const auto ak = hitKeys(ex70big), bk = hitKeys(fa70big);
        EXPECT(ak == bk);  // fast == exhaustive at maxY=70 on this radius
        EXPECT(std::binary_search(ak.begin(), ak.end(), HKey{63, -146432, -39584}, keyLess));
        std::printf("B-001c runSearch amplified(26.3): r=4096 exh@63=%zu fast@70=%zu; "
                    "r=16384 exh@70=%zu fast@70=%zu (sets equal=%d); target HPos63 "
                    "(-131056,-26624) found\n",
                    ex63.hits.size(), fa70.hits.size(), ex70big.hits.size(), fa70big.hits.size(),
                    ak == bk ? 1 : 0);
    }

    gate263_set_tree_version(previousTree);
    gate263_set_world_type(previousWorldType);
    if (previousWorldType != 3) {
        // gate263_set_world_type re-derives d263's code from the previous type.
        EXPECT_EQ(d263_world_type(), previousWorldType == 1 ? 1 : 0);
    }
}

// B-002: other Java version groups' world-type/terrain adaptation.  Real
// server oracles (seed -143551518615525778, amplified terrain-only, frozen):
//   16-chunk heightmaps are identical to 26.3 for ALL seven groups;
//   26.4 differs from 26.3/legacy at three rare columns (±1), all reproduced
//   by the existing upscale264 path (versionId 6);
//   real amplified swamp-hut set in the 16 sampled 5x5 regions is identical
//   for 1.21.3/1.21.4/1.21.5 and matched by CPU exhaustive 13/13.
void testB002VersionAdaptation() {
    const std::uint64_t seed = static_cast<std::uint64_t>(kKnownSeed);
    const int previousTree = gate263_tree_version();
    const int previousWorldType = gate263_world_type();
    struct Sample { int cx, cz; };
    static const Sample samples[16] = {
        {-1171312, -1137883}, {938, -174}, {478287, -1681613}, {-784240, 854357},
        {515500, 1079060}, {750532, -42620}, {-1695826, 1270252}, {1824390, -784960},
        {908439, -1128692}, {-853420, -1369459}, {-1172276, 390280}, {-3326, -2235},
        {107, 260}, {0, 0}, {5000, 5000}, {-10000, 8000},
    };
    // FNV-1a over the 16x256 real amplified heightmap values (sample order).
    // Identical for 1.21.3 / 1.21.4 / 1.21.5 / 26.1.2 / 26.2 / 26.3 / 26.4.
    const std::uint64_t kAmp16Hash = 0x951cc8bd72fc849cULL;
    bool allHash = true;
    for (int vid = 0; vid <= 10; ++vid) {
        gate263_set_tree_version(java263::gateTreeForVersion(vid));
        gate263_set_world_type(3);
        java263_ctx* ctx = java263_ctx_create(seed);
        EXPECT(ctx != nullptr);
        if (!ctx) continue;
        std::uint64_t x = 1469598103934665603ULL;
        for (const Sample& s : samples) {
            int h[256];
            java263_eval_chunk(ctx, s.cx, s.cz, 1, h);
            for (int i = 0; i < 256; ++i) {
                x ^= static_cast<std::uint32_t>(h[i]);
                x *= 1099511628211ULL;
            }
        }
        EXPECT_EQ(x, kAmp16Hash);
        if (x != kAmp16Hash) allHash = false;
        java263_ctx_destroy(ctx);
    }
    std::printf("B-002 version adaptation: 11 groups amplified 16-chunk oracle hash "
                "equals real 0x951cc8bd72fc849c: %d\n", allHash ? 1 : 0);

    // 26.4 upscale-sensitive columns: oracle 26.4 values 96/101/74 at these
    // (cx,cz,idx); the shared non-upscale engine gives 26.3/legacy 97/102/73.
    struct Col { int cx, cz, idx, v264, v263; };
    static const Col cols[3] = {
        {107, 259, 111, 96, 97},
        {-1695827, 1270253, 196, 101, 102},
        {1824391, -784962, 188, 74, 73},
    };
    for (const Col& c : cols) {
        int h[256];
        gate263_set_tree_version(java263::gateTreeForVersion(6));
        gate263_set_world_type(3);
        java263_ctx* ctx6 = java263_ctx_create(seed);
        EXPECT(ctx6 != nullptr);
        if (ctx6) {
            java263_eval_chunk(ctx6, c.cx, c.cz, 1, h);
            EXPECT_EQ(h[c.idx], c.v264);
            java263_ctx_destroy(ctx6);
        }
        gate263_set_tree_version(java263::gateTreeForVersion(0));
        gate263_set_world_type(3);
        java263_ctx* ctx0 = java263_ctx_create(seed);
        EXPECT(ctx0 != nullptr);
        if (ctx0) {
            java263_eval_chunk(ctx0, c.cx, c.cz, 1, h);
            EXPECT_EQ(h[c.idx], c.v263);
            java263_ctx_destroy(ctx0);
        }
    }
    std::printf("B-002 26.4 upscale oracle columns (107,259)#111=96; "
                "(-1695827,1270253)#196=101; (1824391,-784962)#188=74\n");

    // Real amplified hut at chunk (-784240,854357), BB origin
    // (-12547840,63,13669712), HPos=63: found by exact CPU search for every
    // Java group (1.21.5 real oracle also has this hit; 13/13 box match).
    bool allHit = true;
    for (int vid = 0; vid <= 6; ++vid) {
        SearchConfig cfg = defaultSearchConfig();
        cfg.seed = kKnownSeed;
        cfg.versionId = vid;
        cfg.worldType = WorldGenType::Amplified;
        cfg.centerX = -12547840;
        cfg.centerZ = 13669712;
        cfg.radius = 128;
        cfg.lowYMin = -64;
        cfg.lowYThreshold = 63;
        cfg.javaSearchMode = 1;  // CPU exhaustive (exact)
        cfg.gpuAccel = false;
        cfg.threads = 0;
        cfg.maxResults = 0;
        const SearchOutcome o = runSearch(cfg);
        EXPECT(o.error == SearchError::None && o.progress.completed);
        bool found = false;
        for (const SearchHit& h : o.hits) {
            if (h.x == -12547840 && h.z == 13669712 && h.approxY == 63) found = true;
        }
        EXPECT(found);
        if (!found) allHit = false;
    }
    std::printf("B-002 real amplified hit (-12547840,63,13669712) exact in all 7 groups: %d\n",
                allHit ? 1 : 0);

    // LargeBiomes real terrain-only oracles (1.21.5, 26.2, 26.4): the 16
    // sampled chunks are identical for 1.21.5/26.2; 26.4's upscaled path has
    // its own verified 16-chunk hash.  Versions 0..5 share the legacy hash.
    const std::uint64_t kLargeHashLegacy = 0x0dcc5188d8b40650ULL;
    const std::uint64_t kLargeHash264 = 0x35233e72129030ffULL;
    bool largeHashOk = true;
    for (int vid = 0; vid <= 6; ++vid) {
        gate263_set_tree_version(java263::gateTreeForVersion(vid));
        gate263_set_world_type(1);  // LargeBiomes
        java263_ctx* ctx = java263_ctx_create(seed);
        EXPECT(ctx != nullptr);
        if (!ctx) continue;
        std::uint64_t x = 1469598103934665603ULL;
        for (const Sample& s : samples) {
            int h[256];
            java263_eval_chunk(ctx, s.cx, s.cz, 1, h);
            for (int i = 0; i < 256; ++i) {
                x ^= static_cast<std::uint32_t>(h[i]);
                x *= 1099511628211ULL;
            }
        }
        const std::uint64_t expected = vid == 6 ? kLargeHash264 : kLargeHashLegacy;
        EXPECT_EQ(x, expected);
        if (x != expected) largeHashOk = false;
        java263_ctx_destroy(ctx);
    }
    std::printf("B-002 LargeBiomes 16-chunk real oracles: 1.21.5/26.2 legacy hash "
                "0x0dcc5188d8b40650; 26.4 upscaled 0x35233e72129030ff; 7 groups ok=%d\n",
                largeHashOk ? 1 : 0);

    gate263_set_tree_version(previousTree);
    gate263_set_world_type(previousWorldType);
    if (previousWorldType != 3) {
        EXPECT_EQ(d263_world_type(), previousWorldType == 1 ? 1 : 0);
    }
}

// B-003: remaining old Java groups (ids 7..10 = 1.20–1.20.6, 1.19.3–1.19.4,
// 1.19–1.19.2, 1.18–1.18.2).  Real default terrain-only oracles:
//   1.20.6 / 1.19.4 16 sampled chunks = 0 column diff vs the shared engine;
//   every old group's amplified 16-chunk oracle hash is the same 0x951c...;
//   1.20.6/1.19.4 full worlds (1345/1762 chunks) differ only in 70 legacy
//   columns (24 chunks, mostly ±1; a few cave/fluid columns up to 43) —
//   same residual class as the other legacy groups.
void testB003OldJavaVersions() {
    const std::uint64_t seed = static_cast<std::uint64_t>(kKnownSeed);
    const int prevTree = gate263_tree_version();
    const int prevWorldType = gate263_world_type();
    EXPECT(biome18_validate_tree() == 0);
    EXPECT(biome192_validate_tree() == 0);
    EXPECT(biome194_validate_tree() == 0);
    EXPECT(biome120_validate_tree() == 0);

    struct Sample { int cx, cz; };
    static const Sample samples[16] = {
        {-1171312, -1137883}, {938, -174}, {478287, -1681613}, {-784240, 854357},
        {515500, 1079060}, {750532, -42620}, {-1695826, 1270252}, {1824390, -784960},
        {908439, -1128692}, {-853420, -1369459}, {-1172276, 390280}, {-3326, -2235},
        {107, 260}, {0, 0}, {5000, 5000}, {-10000, 8000},
    };
    const std::uint64_t kDefault16Hash = 0x0862f8bfda266577ULL;
    const std::uint64_t kAmp16Hash = 0x951cc8bd72fc849cULL;
    bool defaultOk = true, ampOk = true;
    for (int vid = 7; vid <= 10; ++vid) {
        gate263_set_tree_version(java263::gateTreeForVersion(vid));
        gate263_set_world_type(0);
        java263_ctx* ctx = java263_ctx_create(seed);
        EXPECT(ctx != nullptr);
        if (!ctx) continue;
        std::uint64_t x = 1469598103934665603ULL;
        for (const Sample& s : samples) {
            int h[256];
            java263_eval_chunk(ctx, s.cx, s.cz, 1, h);
            for (int i = 0; i < 256; ++i) {
                x ^= static_cast<std::uint32_t>(h[i]);
                x *= 1099511628211ULL;
            }
        }
        EXPECT_EQ(x, kDefault16Hash);  // real 1.20.6 & 1.19.4 terrain-only hash
        if (x != kDefault16Hash) defaultOk = false;
        java263_ctx_destroy(ctx);
        // Amplified 16-chunk hash is identical to 26.3/1.20.6 real oracle.
        gate263_set_world_type(3);
        java263_ctx* actx = java263_ctx_create(seed);
        EXPECT(actx != nullptr);
        if (actx) {
            std::uint64_t ax = 1469598103934665603ULL;
            for (const Sample& s : samples) {
                int h[256];
                java263_eval_chunk(actx, s.cx, s.cz, 1, h);
                for (int i = 0; i < 256; ++i) {
                    ax ^= static_cast<std::uint32_t>(h[i]);
                    ax *= 1099511628211ULL;
                }
            }
            EXPECT_EQ(ax, kAmp16Hash);
            if (ax != kAmp16Hash) ampOk = false;
            int h[256];
            java263_eval_chunk_footprint(actx, 938, -174, 1, h);
            EXPECT_EQ(java263_mean_height(h, 15008, -2784, 15016, -2778), 107);
            java263_ctx_destroy(actx);
        }
    }
    std::printf("B-003 old Java groups: default 16-chunk hash 0x0862f8bfda266577 == "
                "real 1.20.6/1.19.4 (%d); amplified hash == real 1.20.6 (%d)\n",
                defaultOk ? 1 : 0, ampOk ? 1 : 0);

    // Known default hit (15008,-54,-2784): old RTree gates + CPU fast/exhaustive
    // + no false trial/trail/ancient risk flags.
    bool oldHitOk = true, oldFlagsClean = true;
    for (int vid = 7; vid <= 10; ++vid) {
        gate263_set_tree_version(java263::gateTreeForVersion(vid));
        gate263_set_world_type(0);
        gate263_init(seed);
        EXPECT_EQ(gate263_start_y(15008, -2784), -55);
        EXPECT_EQ(gate263_gate(-55, 3752, -696), 1);
        EXPECT_EQ(gate263_precheck(3752, -696), 1);
        for (int mode = 0; mode <= 1; ++mode) {
            SearchConfig cfg = defaultSearchConfig();
            cfg.seed = kKnownSeed;
            cfg.versionId = vid;
            cfg.worldType = WorldGenType::Default;
            cfg.centerX = 15008;
            cfg.centerZ = -2784;
            cfg.radius = 128;
            cfg.lowYMin = -64;
            cfg.lowYThreshold = -40;
            cfg.javaSearchMode = mode;
            cfg.gpuAccel = false;
            cfg.threads = 0;
            cfg.maxResults = 0;
            const SearchOutcome o = runSearch(cfg);
            EXPECT(o.error == SearchError::None && o.progress.completed);
            bool found = false;
            for (const SearchHit& h : o.hits) {
                if (h.x == 15008 && h.z == -2784 && h.approxY == -54) {
                    found = true;
                    if (h.earlyRiskFlags != 0 || h.hposRisk) oldFlagsClean = false;
                }
            }
            EXPECT(found);
            if (!found) oldHitOk = false;
        }
    }
    std::printf("B-003 old Java groups: known default hit found by CPU fast+exhaustive "
                "in all 4 old groups=%d; early-risk flags clean=%d\n",
                oldHitOk ? 1 : 0, oldFlagsClean ? 1 : 0);

    gate263_set_tree_version(prevTree);
    gate263_set_world_type(prevWorldType);
    if (prevWorldType != 3) {
        EXPECT_EQ(d263_world_type(), prevWorldType == 1 ? 1 : 0);
    }
}

// 2027-01-01 residual-fix regression: the last true legacy boundary columns.
//   1) float32->legacy double final_density fallback fixes density==0/near-zero
//      boundary cells (default far y68; amplified y64 at -784239,854357 and
//      y240 at 908437,-1128692).  Hash = real old server oracle full chunk.
//   2) spread263 source conversion now matches vanilla FlowingFluid.getNewLiquid
//      (needs solid/source below), fixing the 2 default spread columns
//      (1824390,-784961 / 1824391,-784959).  26.3 real default also = 62.
//   3) 26.4 amplified stays at the old-version-independent 65/241 values.
//   4) 938,-174 spread control hash remains identical to 1.20.6 real oracle.
void testB003LegacyResidualFix() {
    const std::uint64_t seed = static_cast<std::uint64_t>(kKnownSeed);
    const int prevTree = gate263_tree_version();
    const int prevWorldType = gate263_world_type();
    struct Case {
        int vid, wt, cx, cz;
        std::uint64_t hash;
        int idx, val;
        const char* what;
    };
    static const Case cases[] = {
        {7, 0, 1824390, -784961, 0x27c16b56e2b75041ULL, 216, 62, "old default spread A"},
        {7, 0, 1824391, -784959, 0x683d7f7dd80e57bfULL, 186, 62, "old default spread B"},
        {3, 0, 2010, -1993, 0x0a1749bf0057f2e4ULL, 43, 69, "old default far density boundary"},
        {3, 3, -784239, 854357, 0x0fcd2ee9be5d07f9ULL, 250, 64, "old amp density boundary 1"},
        {3, 3, 908437, -1128692, 0x39e9749b66fc660dULL, 121, 182, "old amp density boundary 2"},
        {0, 0, 1824390, -784961, 0x27c16b56e2b75041ULL, 216, 62, "26.3 default spread A"},
        {0, 0, 1824391, -784959, 0x683d7f7dd80e57bfULL, 186, 62, "26.3 default spread B"},
        {6, 3, -784239, 854357, 0x33374ab6d06c1b40ULL, 250, 65, "26.4 amp unchanged 1"},
        {6, 3, 908437, -1128692, 0xd257aa3a581576a4ULL, 121, 241, "26.4 amp unchanged 2"},
    };
    bool all = true;
    for (const Case& c : cases) {
        gate263_set_tree_version(java263::gateTreeForVersion(c.vid));
        gate263_set_world_type(c.wt);
        java263_ctx* ctx = java263_ctx_create(seed);
        EXPECT(ctx != nullptr);
        if (!ctx) continue;
        int h[256];
        java263_eval_chunk(ctx, c.cx, c.cz, 1, h);
        std::uint64_t x = 1469598103934665603ULL;
        for (int i = 0; i < 256; ++i) { x ^= static_cast<std::uint32_t>(h[i]); x *= 1099511628211ULL; }
        EXPECT_EQ(x, c.hash);
        EXPECT_EQ(h[c.idx], c.val);
        if (x != c.hash || h[c.idx] != c.val) { all = false; std::printf("  residual-fix FAIL: %s\n", c.what); }
        java263_ctx_destroy(ctx);
    }
    gate263_set_tree_version(java263::gateTreeForVersion(7));
    gate263_set_world_type(0);
    java263_ctx* ctx = java263_ctx_create(seed);
    if (ctx) {
        int h[256];
        java263_eval_chunk(ctx, 938, -174, 1, h);
        std::uint64_t x = 1469598103934665603ULL;
        for (int i = 0; i < 256; ++i) { x ^= static_cast<std::uint32_t>(h[i]); x *= 1099511628211ULL; }
        EXPECT_EQ(x, 0xbca49f70b85c4815ULL);  // 1.20.6 real oracle chunk 938,-174
        java263_ctx_destroy(ctx);
    }
    std::printf("B-003 residual fix: 9 legacy boundary/spread oracle chunk hashes + "
                "938 spread control: %d\n", all ? 1 : 0);
    gate263_set_tree_version(prevTree);
    gate263_set_world_type(prevWorldType);
}

// CORE-02: pillagerOutpostFrequency() takes block coordinates; the call site
// passed chunk coordinates (double shift), dropping conservative outpost risk.
void testCore02OutpostRisk() {
    struct Case { int cx, cz, hpos; };
    const Case cases[] = {
        {4931, -3291, 63}, {-1151, -1326, 63}, {2822, -312, 63},
        {-1041, -27, 63}, {2422, 398, 65},
    };
    int flagged = 0;
    for (const Case& c : cases) {
        const java263::HutPrediction p = java263::predictSwampHutVersion(
            static_cast<std::uint64_t>(kKnownSeed), c.cx, c.cz, 0);
        EXPECT(p.placement_candidate);
        EXPECT(p.gate_ok);
        EXPECT_EQ(p.hpos, c.hpos);
        EXPECT((p.earlyRiskFlags & java263::kRiskOtherBeardCoarse) != 0);
        EXPECT(p.hposRisk());
        if ((p.earlyRiskFlags & java263::kRiskOtherBeardCoarse) != 0 && p.hposRisk()) ++flagged;
        const std::uint32_t flags = java263::evaluateEarlyRiskVersion(
            static_cast<std::uint64_t>(kKnownSeed), c.cx, c.cz, p.hpos, p.gate_ok, 0);
        EXPECT((flags & java263::kRiskOtherBeardCoarse) != 0);
    }
    EXPECT_EQ(flagged, 5);

    // The real outpost is a placement candidate at chunk (4931,-3293), within
    // the +/-6 chunk coarse radius of candidate (4931,-3291); its legacy_type_1
    // frequency passes for block origin (4931*16,-3293*16).  The fix makes the
    // candidate carry kRiskOtherBeardCoarse (0x40) and hposRisk=true.
    const java263::HutPrediction anchor = java263::predictSwampHutVersion(
        static_cast<std::uint64_t>(kKnownSeed), 4931, -3291, 0);
    EXPECT_EQ(anchor.earlyRiskFlags & java263::kRiskOtherBeardCoarse, 0x40u);
    EXPECT(anchor.hposRisk());

    // Unaffected clean oracle candidate: no outpost/village/trail nearby.
    const java263::HutPrediction target = java263::predictSwampHutVersion(
        static_cast<std::uint64_t>(kKnownSeed), 938, -174, 0);
    EXPECT(target.placement_candidate && target.gate_ok);
    EXPECT_EQ(target.earlyRiskFlags, 0u);
    EXPECT(!target.hposRisk());
    std::printf("CORE-02 outpost risk: 4931,-3291 gate=%d hpos=%d flags=0x%x hposRisk=%d; "
                "5/5 outpost-near candidates flagged 0x40/hposRisk=1; target 938,-174 flags=0\n",
                anchor.gate_ok ? 1 : 0, anchor.hpos, anchor.earlyRiskFlags,
                anchor.hposRisk() ? 1 : 0);
}

// CORE-03: GPU preflight failures must not be cached for the whole process.
// Runs BEFORE testGpuFastPath() so the process-global runtime is still fresh.
// WF_GPU_DISABLE injects a device-stage failure; WF_GPU_FAIL_RUNTIME_ONCE
// (QA-only, one-shot) injects a failure after the full runtime is built so the
// partial context/queue/program/kernel cleanup and rebuild path is exercised.
void testCore03GpuRetry() {
    namespace gpu = witchfinder::java263::gpu;
    _putenv_s("WF_GPU_FAIL_RUNTIME_ONCE", "");
    _putenv_s("WF_GPU_DISABLE", "1");

    // Lightweight device probe must not cache the env failure either.
    const gpu::DeviceInfo devDisabled = gpu::probeDevice();
    EXPECT(!devDisabled.available);
    EXPECT(devDisabled.error.find("WF_GPU_DISABLE") != std::string::npos);

    // Full preflight: first probe fails at ensureDevice and is not cached.
    const gpu::DeviceInfo first = gpu::probe();
    EXPECT(!first.available);
    EXPECT(first.error.find("WF_GPU_DISABLE") != std::string::npos);

    // Clear the env fault and inject a one-shot runtime-build failure.  The
    // probe must re-attempt (not return the old WF_GPU_DISABLE error).
    _putenv_s("WF_GPU_DISABLE", "0");
    _putenv_s("WF_GPU_FAIL_RUNTIME_ONCE", "1");
    const gpu::DeviceInfo second = gpu::probe();
    const bool injected =
        second.error.find("WF_GPU_FAIL_RUNTIME_ONCE") != std::string::npos;
    if (injected) {
        EXPECT(!second.available);
        _putenv_s("WF_GPU_FAIL_RUNTIME_ONCE", "");
        // Partial context/queue/programs/kernels were released; rebuild.
        const gpu::DeviceInfo third = gpu::probe();
        EXPECT(third.available);
        EXPECT(third.error.empty());
        // Success is cached: repeated probes stay available without rebuilding.
        const gpu::DeviceInfo fourth = gpu::probe();
        EXPECT(fourth.available);

        // A real GPU search must work immediately after the retry.
        SearchConfig cfg = defaultSearchConfig();
        cfg.seed = kKnownSeed;
        cfg.centerX = 15008;
        cfg.centerZ = -2784;
        cfg.radius = 1024;
        cfg.lowYThreshold = -40;
        cfg.maxResults = 10;
        cfg.threads = 4;
        cfg.gpuAccel = true;
        const SearchOutcome out = runSearch(cfg);
        EXPECT(out.usedGpu);
        EXPECT(out.error == SearchError::None && out.progress.completed);
        EXPECT_EQ(out.hits.size(), 1u);
        std::printf("CORE-03 GPU retry: disable->fail; clear->retried and injected runtime "
                    "failure; retry->available=1; cached probe available=1; GPU search usedGpu=1 "
                    "hits=%zu\n", out.hits.size());
    } else {
        // No usable OpenCL GPU on this machine: the second probe must still
        // have re-attempted (its error is a real OpenCL/build error, not the
        // stale env-disable failure).
        EXPECT(second.error.find("WF_GPU_DISABLE") == std::string::npos);
        EXPECT(!second.available);
        _putenv_s("WF_GPU_FAIL_RUNTIME_ONCE", "");
        const gpu::DeviceInfo third = gpu::probe();
        EXPECT(third.error.find("WF_GPU_DISABLE") == std::string::npos);
        std::printf("CORE-03 GPU retry (no usable GPU): disable->fail; clear->re-attempted "
                    "error='%s'\n", third.error.c_str());
    }
    _putenv_s("WF_GPU_DISABLE", "");
    _putenv_s("WF_GPU_FAIL_RUNTIME_ONCE", "");
}

struct LiveHitsSummary {
    int events = 0;
    int midEvents = 0;
    int midWithHits = 0;
    int maxMidHits = 0;
    int lastMidHits = 0;
    bool monotonic = true;
    bool lastCompleted = false;
    int lastCompletedHits = 0;
};

LiveHitsSummary summarizeLiveHits(const std::vector<SearchProgress>& events, int maxHits) {
    LiveHitsSummary s;
    int prev = 0;
    for (const SearchProgress& p : events) {
        ++s.events;
        if (p.hits < prev || p.hits > maxHits) s.monotonic = false;
        prev = p.hits;
        if (!p.completed) {
            ++s.midEvents;
            if (p.hits > 0) ++s.midWithHits;
            if (p.hits > s.maxMidHits) s.maxMidHits = p.hits;
            s.lastMidHits = p.hits;
        } else {
            s.lastCompleted = true;
            s.lastCompletedHits = p.hits;
        }
    }
    return s;
}

// CORE-04: Java SearchProgress.hits must reflect hits as soon as they are
// known (not stay 0 until the completed callback).
void testCore04LiveHits() {
    // A. r=1024 default 26.4 fast search: single-thread path (25 regions), 1 hit.
    {
        SearchConfig cfg = defaultSearchConfig();
        cfg.seed = kKnownSeed;
        cfg.platform = Platform::Java;
        cfg.versionId = 6;
        cfg.centerX = 15008;
        cfg.centerZ = -2784;
        cfg.radius = 1024;
        cfg.lowYThreshold = -40;
        cfg.lowYMin = -64;
        cfg.javaSearchMode = 0;
        cfg.threads = 4;
        cfg.gpuAccel = false;
        cfg.maxResults = 10;
        ProgressLog log;
        const SearchOutcome o = runSearch(cfg, nullptr,
                                          [&](const SearchProgress& p) { log.add(p); });
        const auto ev = log.snapshot();
        EXPECT(o.error == SearchError::None && o.progress.completed);
        EXPECT_EQ(o.hits.size(), 1u);
        EXPECT_EQ(o.progress.hits, 1);
        EXPECT(!log.overlapped.load());
        const LiveHitsSummary s = summarizeLiveHits(ev, 1);
        EXPECT(s.monotonic);
        EXPECT(s.midEvents >= 1);
        EXPECT(s.midWithHits >= 1);
        EXPECT_EQ(s.maxMidHits, 1);
        EXPECT(s.lastCompleted);
        EXPECT_EQ(s.lastCompletedHits, 1);
        EXPECT_EQ(ev.back().hits, 1);
        std::printf("CORE-04 live hits A (r=1024 cpu fast threads=4): events=%d midEvents=%d "
                    "midWithHits=%d maxMidHits=%d lastMidHits=%d completedHits=%d outcomeHits=%zu\n",
                    s.events, s.midEvents, s.midWithHits, s.maxMidHits, s.lastMidHits,
                    s.lastCompletedHits, o.hits.size());
    }

    // B. Low-level API with the optional liveHits out-parameter.
    {
        std::atomic<int> live{0};
        int finalRowHits = -1;
        const auto r = java263::searchSwampHutExactVersion(
            static_cast<std::uint64_t>(kKnownSeed),
            15008 - 1024, 15008 + 1024, -2784 - 1024, -2784 + 1024,
            -40, 6, false, -64, 0, nullptr,
            [&](std::int64_t done, std::int64_t total) {
                if (done == total) finalRowHits = live.load(std::memory_order_relaxed);
            },
            &live);
        EXPECT_EQ(r.hits.size(), 1u);
        EXPECT_EQ(live.load(), 1);
        EXPECT_EQ(finalRowHits, 1);
        std::printf("CORE-04 live hits B (searchSwampHutExactVersion liveHits): "
                    "finalRowHits=%d live=%d hits=%zu\n",
                    finalRowHits, live.load(), r.hits.size());
    }

    // C. Parallel CPU path + maxResults truncation: 33 total hits, 10 returned.
    //    progress.hits stays the pre-truncation total (33) throughout.
    {
        SearchConfig cfg = defaultSearchConfig();
        cfg.seed = kKnownSeed;
        cfg.versionId = 6;
        cfg.centerX = 0;
        cfg.centerZ = 0;
        cfg.radius = 10239;
        cfg.lowYThreshold = 320;
        cfg.lowYMin = -64;
        cfg.javaSearchMode = 0;
        cfg.threads = 12;
        cfg.gpuAccel = false;
        cfg.maxResults = 10;
        ProgressLog log;
        const SearchOutcome o = runSearch(cfg, nullptr,
                                          [&](const SearchProgress& p) { log.add(p); });
        const auto ev = log.snapshot();
        EXPECT(o.error == SearchError::None && o.progress.completed);
        EXPECT_EQ(o.hits.size(), 10u);
        EXPECT_EQ(o.progress.hits, 33);
        EXPECT(!log.overlapped.load());
        const LiveHitsSummary s = summarizeLiveHits(ev, 33);
        EXPECT(s.monotonic);
        EXPECT(s.midWithHits >= 1);
        EXPECT_EQ(s.maxMidHits, 33);
        EXPECT_EQ(s.lastMidHits, 33);
        EXPECT_EQ(s.lastCompletedHits, 33);
        EXPECT_EQ(ev.back().hits, 33);
        std::printf("CORE-04 live hits C (r=10239 thr=320 threads=12 maxResults=10): "
                    "events=%d midEvents=%d midWithHits=%d maxMidHits=%d lastMidHits=%d "
                    "completedHits=%d returned=%zu progressHits=%d\n",
                    s.events, s.midEvents, s.midWithHits, s.maxMidHits, s.lastMidHits,
                    s.lastCompletedHits, o.hits.size(), o.progress.hits);
    }

    // D. Default range (radius 262144) fast CPU: the canonical default search
    //    also carries its hit in a non-completed event.
    {
        SearchConfig cfg = defaultSearchConfig();
        cfg.seed = kKnownSeed;
        cfg.threads = 12;
        ProgressLog log;
        const SearchOutcome o = runSearch(cfg, nullptr,
                                          [&](const SearchProgress& p) { log.add(p); });
        const auto ev = log.snapshot();
        EXPECT(o.error == SearchError::None && o.progress.completed);
        EXPECT_EQ(o.hits.size(), 1u);
        EXPECT_EQ(o.progress.hits, 1);
        EXPECT(!log.overlapped.load());
        const LiveHitsSummary s = summarizeLiveHits(ev, 1);
        EXPECT(s.monotonic);
        EXPECT(s.midWithHits >= 1);
        EXPECT_EQ(s.maxMidHits, 1);
        EXPECT_EQ(s.lastMidHits, 1);
        EXPECT_EQ(s.lastCompletedHits, 1);
        std::printf("CORE-04 live hits D (default r=262144 cpu fast threads=12): "
                    "events=%d midEvents=%d midWithHits=%d maxMidHits=%d lastMidHits=%d "
                    "completedHits=%d outcomeHits=%zu\n",
                    s.events, s.midEvents, s.midWithHits, s.maxMidHits, s.lastMidHits,
                    s.lastCompletedHits, o.hits.size());
    }

    // E. GPU fast path (when a usable GPU is present): hits are only known
    //    after the exact gate + 63-column HPos finish; the last non-completed
    //    progress event must already carry the known total.
    if (witchfinder::java263::gpu::probe().available) {
        SearchConfig cfg = defaultSearchConfig();
        cfg.seed = kKnownSeed;
        cfg.versionId = 6;
        cfg.centerX = 15008;
        cfg.centerZ = -2784;
        cfg.radius = 4096;
        cfg.lowYThreshold = -40;
        cfg.lowYMin = -64;
        cfg.javaSearchMode = 0;
        cfg.threads = 12;
        cfg.gpuAccel = true;
        cfg.maxResults = 10;
        ProgressLog log;
        const SearchOutcome o = runSearch(cfg, nullptr,
                                          [&](const SearchProgress& p) { log.add(p); });
        const auto ev = log.snapshot();
        EXPECT(o.usedGpu);
        EXPECT(o.error == SearchError::None && o.progress.completed);
        EXPECT_EQ(o.hits.size(), 1u);
        EXPECT_EQ(o.progress.hits, 1);
        EXPECT(!log.overlapped.load());
        const LiveHitsSummary s = summarizeLiveHits(ev, 1);
        EXPECT(s.monotonic);
        EXPECT(s.midWithHits >= 1);
        EXPECT_EQ(s.maxMidHits, 1);
        EXPECT_EQ(s.lastMidHits, 1);
        EXPECT_EQ(s.lastCompletedHits, 1);
        std::printf("CORE-04 live hits E (GPU fast r=4096): events=%d midEvents=%d "
                    "midWithHits=%d maxMidHits=%d lastMidHits=%d completedHits=%d usedGpu=%d\n",
                    s.events, s.midEvents, s.midWithHits, s.maxMidHits, s.lastMidHits,
                    s.lastCompletedHits, o.usedGpu ? 1 : 0);
    } else {
        std::printf("CORE-04 live hits E: skipped (no usable OpenCL GPU)\n");
    }
}

// CORE-06: Java's nextInt(bound) acceptance test `u - v + (bound - 1) >= 0`
// wraps in 32-bit int for u near INT_MAX; the old C expression was signed
// overflow UB.  Build exact pre-draw LCG states whose next(31) is a chosen
// high u (invert the 48-bit LCG) and pin the Java wrap-around outcome + state.
std::uint64_t lcgStateForNext31(std::uint64_t u, std::uint64_t lowBits) {
    std::uint64_t inv = 1;
    for (int i = 0; i < 6; ++i) inv *= 2 - UINT64_C(0x5DEECE66D) * inv;
    inv &= (UINT64_C(1) << 48) - 1;
    const std::uint64_t after =
        ((u & UINT64_C(0x7FFFFFFF)) << 17) | (lowBits & UINT64_C(0x1FFFF));
    return ((after - UINT64_C(0x0B)) * inv) & ((UINT64_C(1) << 48) - 1);
}

void testCore06NextIntOverflow() {
    struct HighCase {
        int bound;
        std::uint64_t u;
        int expected;
        std::uint64_t stateBefore;
        std::uint64_t stateAfter;
    };
    // u values 2147483640..2147483647 (0x7FFFFFF8..0x7FFFFFFF) overflow
    // `u - v + 23` for bound 24; Java wraps negative -> reject + redraw.
    const HighCase high[] = {
        {24, 0x7FFFFFFFULL, 11, 0xa9c5e77c2aa9ULL, 0x42263326000bULL},
        {24, 0x7FFFFFF8ULL, 0, 0xa4aad7f62aa9ULL, 0x11319930000bULL},
        {24, 0x7FFFFFF9ULL, 21, 0x5c40fec02aa9ULL, 0xcf0b660a000bULL},
        {24, 0x7FFFFFF0ULL, 16, 0xe7f9a1a62aa9ULL, 0xffffffe00000ULL},
        {5, 0x7FFFFFFFULL, 4, 0xa9c5e77c2aa9ULL, 0x42263326000bULL},
        {22, 0x7FFFFFFFULL, 19, 0xa9c5e77c2aa9ULL, 0x42263326000bULL},
        {26, 0x7FFFFFFFULL, 7, 0xa9c5e77c2aa9ULL, 0x42263326000bULL},
    };
    for (const HighCase& c : high) {
        const std::uint64_t before = lcgStateForNext31(c.u, 0);
        EXPECT_EQ(before, c.stateBefore);
        lysh_lcg r;
        r.seed = c.stateBefore;
        lysh_lcg probe = r;
        EXPECT_EQ(lysh_lcg_next_bits(&probe, 31), static_cast<int>(c.u));
        const int got = lysh_lcg_next_int_bound(&r, c.bound);
        EXPECT_EQ(got, c.expected);
        EXPECT_EQ(r.seed, c.stateAfter);
    }

    // Largest u that Java accepts for each bound (one draw, no redraw).
    struct BoundaryCase { int bound; std::uint64_t u; int expected; };
    const BoundaryCase boundary[] = {
        {24, 2147483639ULL, 23},
        {5, 2147483644ULL, 4},
        {22, 2147483645ULL, 21},
        {26, 2147483623ULL, 25},
    };
    for (const BoundaryCase& c : boundary) {
        lysh_lcg r;
        r.seed = lcgStateForNext31(c.u, 0);
        const int got = lysh_lcg_next_int_bound(&r, c.bound);
        EXPECT_EQ(got, c.expected);
        EXPECT_EQ(r.seed, c.u << 17);
        EXPECT((static_cast<std::int64_t>(c.u) - static_cast<std::int64_t>(c.u % c.bound) +
                (c.bound - 1)) <= 0x7FFFFFFFLL);
    }

    // Normal-range behaviour is unchanged: pin independent Java Random vectors
    // (including the power-of-two path) for several seeds and bounds.
    struct NormalCase {
        std::uint64_t seed;
        int bound;
        int expected;
        std::uint64_t stateAfter;
    };
    const NormalCase normal[] = {
        {0, 2, 1, 0xbb20b4600a74ULL},
        {0, 24, 0, 0xbb20b4600a74ULL},
        {0, 26, 18, 0xbb20b4600a74ULL},
        {1, 24, 9, 0xbb1ad5732407ULL},
        {1, 26, 17, 0xbb1ad5732407ULL},
        {42, 24, 2, 0xba419d35d646ULL},
        {42, 26, 0, 0xba419d35d646ULL},
        {12345, 3, 1, 0x5c9f20d6b9cfULL},
        {12345, 5, 1, 0x5c9f20d6b9cfULL},
        {12345, 24, 19, 0x5c9f20d6b9cfULL},
        {12345, 26, 9, 0x5c9f20d6b9cfULL},
        {12345, 22, 17, 0x5c9f20d6b9cfULL},
        {719506908782ULL, 24, 16, 0x545ba2d07352ULL},
        {719506908782ULL, 26, 4, 0x545ba2d07352ULL},
    };
    for (const NormalCase& c : normal) {
        lysh_lcg r;
        lysh_lcg_set_seed(&r, c.seed);
        const int got = lysh_lcg_next_int_bound(&r, c.bound);
        EXPECT_EQ(got, c.expected);
        EXPECT_EQ(r.seed, c.stateAfter);
    }
    std::printf("CORE-06 nextInt high-u: 7 overflow cases (u=0x7FFFFFF8..0x7FFFFFFF, "
                "bounds 5/22/24/26) match Java wrap/reject + state; 4 accept-boundary "
                "cases; 14 normal Java vectors unchanged\n");
}

}  // namespace

int main(int argc, char** argv) {
    if (argc > 1 && std::strcmp(argv[1], "--benchmark") == 0) {
        SearchConfig config = defaultSearchConfig();
        int repeat = 1;
        bool dump = false;
        for (int i = 2; i < argc; ++i) {
            const char* opt = argv[i];
            auto value = [&]() -> const char* { return i + 1 < argc ? argv[++i] : ""; };
            if (std::strcmp(opt, "--radius") == 0) {
                config.radius = std::atoll(value());
            } else if (std::strcmp(opt, "--center-x") == 0) {
                config.centerX = std::atoll(value());
            } else if (std::strcmp(opt, "--center-z") == 0) {
                config.centerZ = std::atoll(value());
            } else if (std::strcmp(opt, "--threads") == 0) {
                config.threads = std::atoi(value());
            } else if (std::strcmp(opt, "--seed") == 0) {
                if (!parseSeed(value(), config.seed)) {
                    std::fprintf(stderr, "invalid --seed\n");
                    return 2;
                }
            } else if (std::strcmp(opt, "--threshold") == 0) {
                config.lowYThreshold = std::atoi(value());
            } else if (std::strcmp(opt, "--max-results") == 0) {
                config.maxResults = std::atoi(value());
            } else if (std::strcmp(opt, "--platform") == 0) {
                if (std::strcmp(value(), "bedrock") == 0) {
                    config.platform = Platform::Bedrock;
                    config.versionId = defaultVersionId(Platform::Bedrock);
                } else {
                    config.platform = Platform::Java;
                    config.versionId = defaultVersionId(Platform::Java);
                }
            } else if (std::strcmp(opt, "--version") == 0) {
                config.versionId = std::atoi(value());
            } else if (std::strcmp(opt, "--sim-distance") == 0) {
                config.bedrockSimDistance = std::atoi(value());
            } else if (std::strcmp(opt, "--repeat") == 0) {
                repeat = std::atoi(value());
            } else if (std::strcmp(opt, "--gpu") == 0) {
                config.gpuAccel = true;
            } else if (std::strcmp(opt, "--dump") == 0) {
                dump = true;
            } else {
                std::fprintf(stderr, "unknown benchmark option: %s\n", opt);
                return 2;
            }
        }
        if (repeat < 1) repeat = 1;

        std::vector<double> times;
        SearchOutcome outcome;
        int lastHits = -1;
        int lastCoverage = -1;
        for (int r = 0; r < repeat; ++r) {
            const auto start = std::chrono::steady_clock::now();
            outcome = runSearch(config);
            const double elapsed = elapsedSince(start);
            times.push_back(elapsed);
            const int hitValue = config.platform == Platform::Bedrock
                                     ? outcome.progress.hits
                                     : static_cast<int>(outcome.hits.size());
            std::printf(
                "benchmark: seed=%lld regions=%lld threads=%d threshold=%d elapsed=%.3fs "
                "throughput=%.2fMregions/s hits=%d error=%d cancelled=%d completed=%d "
                "processed=%lld\n",
                static_cast<long long>(config.seed),
                static_cast<long long>(outcome.progress.totalRegions), config.threads,
                config.lowYThreshold, elapsed,
                elapsed > 0.0 ? static_cast<double>(outcome.progress.totalRegions) / elapsed / 1e6
                              : 0.0,
                hitValue, static_cast<int>(outcome.error), outcome.cancelled ? 1 : 0,
                outcome.progress.completed ? 1 : 0,
                static_cast<long long>(outcome.progress.processedRegions));
            if (lastHits >= 0 && lastHits != hitValue) {
                std::fprintf(stderr, "ERROR: hit count changed between runs\n");
                return 1;
            }
            lastHits = hitValue;
            if (config.platform == Platform::Bedrock) {
                if (lastCoverage >= 0 && lastCoverage != outcome.coverage.count) {
                    std::fprintf(stderr, "ERROR: coverage count changed between runs\n");
                    return 1;
                }
                lastCoverage = outcome.coverage.count;
            }
        }
        const double best = *std::min_element(times.begin(), times.end());
        std::sort(times.begin(), times.end());
        if (repeat > 1) {
            std::printf("benchmark summary: runs=%d best=%.3fs median=%.3fs\n", repeat, best,
                        times[times.size() / 2]);
        }
        if (config.platform == Platform::Bedrock) {
            std::printf("coverage: valid=%d count=%d center=(%d,%d) totalHuts=%d outer=%d tax=%d legacy=%d\n",
                        outcome.coverage.valid ? 1 : 0, outcome.coverage.count,
                        outcome.coverage.centerX, outcome.coverage.centerZ,
                        outcome.coverage.totalHuts, outcome.coverage.outerRadius,
                        outcome.coverage.chunkTaxicabLimit, outcome.coverage.legacySpawn ? 1 : 0);
            if (!dump) {
                for (const BedrockHut& h : outcome.coverage.huts) {
                    std::printf("  covered x=%d z=%d\n", h.x, h.z);
                }
            }
        } else if (dump) {
            for (const SearchHit& h : outcome.hits) {
                std::printf("hit %d %d %d\n", h.approxY, h.x, h.z);
            }
        } else {
            for (const SearchHit& h : outcome.hits) {
                std::printf("  approxY=%d x=%d z=%d tp=%s\n", h.approxY, h.x, h.z,
                            tpCommand(h).c_str());
            }
        }
        return outcome.error == SearchError::None && outcome.progress.completed ? 0 : 1;
    }

    std::printf("WitchFinder %s core regression tests\n", kAppVersion);
    testSeedParsingAndConfig();
    testVersionRegistry();
    testJavaVersionGroups();
    testKnownPointsAndEstimate();
    testEarlyStopCorrectness();
    testKnownRegionsEndToEnd();
    testCenterRadiusBoundaries();
    testSearchSmallRange();
    testThreadConsistencyAndSorting();
    testJavaRangeModesAndLimits();
    testFastClimateStagedEquivalence();
    testFastVsExhaustiveOracle();
    testCore03GpuRetry();
    testGpuFastPath();
    testBedrockSpawnModel();
    testBedrockAdapterVectors();
    testBedrockWindowVectors();
    testBedrockCoverageSolver();
    testBedrockSearchPipeline();
    testBiomePaletteAndGrid();
    testWorldGenTypes();
    testWorldTypeLargeGateAndClimate();
    testWorldTypeSearchAndSingle();
    testWorldTypeAmplified();
    testB002VersionAdaptation();
    testB003OldJavaVersions();
    testB003LegacyResidualFix();
    testCancellationAndJob();
    testLowyExactPrecisionTier();
    testV031Bedrock96AndJavaFallback();
    testLogBus();
    testCore01Zoom6x6();
    testCore01HeightRegression();
    testCore02OutpostRisk();
    testCore04LiveHits();
    testCore06NextIntOverflow();

    if (g_failures == 0) {
        std::printf("ALL TESTS PASSED (%d checks)\n", g_checks);
        return 0;
    }
    std::fprintf(stderr, "%d test assertion(s) failed (%d checks)\n", g_failures, g_checks);
    return 1;
}
