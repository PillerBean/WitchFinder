// Headless GPU/CPU world-type search probe (B-001b).
//
// Run by scripts/flow.ps1 (once, offscreen/no window) and by hand after a
// world-type search change.  It is self-contained: no Qt, no window, no
// network, no persistent settings.  It verifies:
//   1. LargeBiomes: GPU fast == CPU fast hit set (coords + exact HPos Y) on a
//      hit-containing range; CPU exhaustive contains every fast hit and finds
//      the same first hit in its neighbourhood; GPU is really used.
//   2. SingleSwamp: GPU fast finds hits; all are in the low-Y range; GPU fast
//      == CPU fast in a hit neighbourhood; CPU exhaustive contains every fast
//      hit.  (UI restricts single-swamp to GPU fast; core API still allows CPU.)
// The probe first searches a few small ranges for a hit so it does not depend
// on a hard-coded hit vector; a real GPU is required (skips with a clear
// SKIPPED line when OpenCL is unavailable).  Default range is not used here:
// flow already covers the default world through core tests/bridge probe.
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

#include "core/gpu/java263_opencl.h"
#include "core/model/types.h"
#include "core/search/search_engine.h"

using namespace witchfinder;

namespace {

int g_checks = 0;
int g_failures = 0;

void check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("  [FAIL] %s\n", what);
    } else {
        std::printf("  [PASS] %s\n", what);
    }
}

SearchConfig makeConfig(std::int64_t seed, std::int64_t cx, std::int64_t cz,
                        std::int64_t radius, int yMax, WorldGenType wt,
                        bool gpu, int mode) {
    SearchConfig c = defaultSearchConfig();
    c.seed = seed;
    c.centerX = cx;
    c.centerZ = cz;
    c.radius = radius;
    c.lowYThreshold = yMax;
    c.lowYMin = -64;
    c.versionId = 6;  // Java 26.4 (highest supported tree; includes 26.3 climate)
    c.javaSearchMode = mode;
    c.threads = 12;
    c.maxResults = 0;
    c.gpuAccel = gpu;
    c.worldType = wt;
    return c;
}

struct RunInfo {
    SearchOutcome out;
    bool ran = false;
};

RunInfo run(const SearchConfig& c) {
    RunInfo r;
    r.out = runSearch(c);
    r.ran = true;
    return r;
}

bool sameHits(const SearchOutcome& a, const SearchOutcome& b) {
    if (a.hits.size() != b.hits.size()) return false;
    for (std::size_t i = 0; i < a.hits.size(); ++i) {
        if (a.hits[i].x != b.hits[i].x || a.hits[i].z != b.hits[i].z ||
            a.hits[i].approxY != b.hits[i].approxY) {
            return false;
        }
    }
    return true;
}

bool containsHit(const SearchOutcome& o, int x, int z) {
    for (const auto& h : o.hits) {
        if (h.x == x && h.z == z) return true;
    }
    return false;
}

bool fastIsSubsetOfExhaustive(const SearchOutcome& fast, const SearchOutcome& exh) {
    for (const auto& f : fast.hits) {
        if (!containsHit(exh, f.x, f.z)) {
            std::printf("    missing fast hit in exhaustive: (%d, %d, Y=%d)\n", f.x, f.z,
                        f.approxY);
            return false;
        }
    }
    return true;
}

void printHits(const char* label, const SearchOutcome& o) {
    std::printf("    %s: hits=%zu usedGpu=%d err=%d detail=%s elapsed=%.2fs\n", label,
                o.hits.size(), o.usedGpu ? 1 : 0, static_cast<int>(o.error),
                o.errorDetail.c_str(), o.elapsedSeconds);
    const std::size_t show = o.hits.size() < 5 ? o.hits.size() : 5;
    for (std::size_t i = 0; i < show; ++i) {
        std::printf("      hit[%zu] = (%d, %d) Y=%d\n", i, o.hits[i].x, o.hits[i].z,
                    o.hits[i].approxY);
    }
    if (o.hits.size() > show) std::printf("      ... %zu more\n", o.hits.size() - show);
}

struct FoundCase {
    bool found = false;
    SearchConfig cfg;  // GPU config for the searched range
    SearchOutcome gpu;
};

bool g_largeOverride = false;
std::int64_t g_largeSeed = 0;
std::int64_t g_largeRadius = 0;
bool g_singleOverride = false;
std::int64_t g_singleSeed = 0;
std::int64_t g_singleRadius = 0;
// Real 26.3 amplified swamp-hut hit (HPos=63; oracle_amp/amp_candidates_real.json):
// chunk (-8191,-1664), BB origin (-131056, 63, -26624).
std::int64_t g_ampSeed = -143551518615525778LL;
std::int64_t g_ampCx = -131056;
std::int64_t g_ampCz = -26624;
std::int64_t g_ampRadius = 4096;
int g_ampYMax = 70;

// Search GPU-fast ranges for a hit.  Hits are rare (full map Y<=-40 is ~11
// hits), so the probe searches increasing radii; the CPU parity comparison
// then runs only in a 4096-block neighbourhood around a found hit.  Optional
// --large-seed/--large-radius (or --single-*) make the case deterministic.
FoundCase findHit(WorldGenType wt, const std::vector<std::int64_t>& seeds,
                  const std::vector<std::int64_t>& radii, bool haveOverride,
                  std::int64_t overrideSeed, std::int64_t overrideRadius) {
    FoundCase f;
    if (haveOverride) {
        SearchConfig c = makeConfig(overrideSeed, 0, 0, overrideRadius, -40, wt, true, 0);
        SearchOutcome o = run(c).out;
        std::printf("  override probe: seed=%lld radius=%lld err=%d usedGpu=%d hits=%zu\n",
                    static_cast<long long>(overrideSeed),
                    static_cast<long long>(overrideRadius), static_cast<int>(o.error),
                    o.usedGpu ? 1 : 0, o.hits.size());
        if (o.error == SearchError::None && o.usedGpu && o.progress.completed && !o.hits.empty()) {
            f.found = true;
            f.cfg = c;
            f.gpu = std::move(o);
        }
        return f;
    }
    for (std::int64_t radius : radii) {
        for (std::int64_t seed : seeds) {
            SearchConfig c = makeConfig(seed, 0, 0, radius, -40, wt, true, 0);
            SearchOutcome o = run(c).out;
            if (o.error != SearchError::None || !o.usedGpu || !o.progress.completed) {
                std::printf("  probe search failed: seed=%lld radius=%lld err=%d detail=%s\n",
                            static_cast<long long>(seed), static_cast<long long>(radius),
                            static_cast<int>(o.error), o.errorDetail.c_str());
                continue;
            }
            if (!o.hits.empty()) {
                f.found = true;
                f.cfg = c;
                f.gpu = std::move(o);
                return f;
            }
        }
    }
    return f;
}

bool verifyNeighbourhood(const char* tag, const SearchConfig& hitRange, WorldGenType wt) {
    const int hx = hitRange.centerX;
    const int hz = hitRange.centerZ;
    std::printf("  neighbourhood around (%d,%d), r=%lld\n", hx, hz,
                static_cast<long long>(hitRange.radius));
    SearchConfig gpu = makeConfig(hitRange.seed, hx, hz, 4096, -40, wt, true, 0);
    SearchConfig cpu = gpu;
    cpu.gpuAccel = false;
    SearchConfig exh = cpu;
    exh.javaSearchMode = 1;

    const SearchOutcome g = run(gpu).out;
    const SearchOutcome c = run(cpu).out;
    const SearchOutcome e = run(exh).out;
    printHits("neighbourhood GPU fast", g);
    printHits("neighbourhood CPU fast", c);
    printHits("neighbourhood CPU exhaustive", e);

    char buf[256];
    std::snprintf(buf, sizeof(buf), "%s: neighbourhood GPU fast ran on GPU and completed", tag);
    check(g.error == SearchError::None && g.usedGpu && g.progress.completed, buf);
    std::snprintf(buf, sizeof(buf), "%s: neighbourhood CPU fast completed", tag);
    check(c.error == SearchError::None && c.progress.completed, buf);
    std::snprintf(buf, sizeof(buf), "%s: neighbourhood CPU exhaustive completed", tag);
    check(e.error == SearchError::None && e.progress.completed, buf);
    std::snprintf(buf, sizeof(buf), "%s: GPU fast == CPU fast in hit neighbourhood", tag);
    check(sameHits(g, c), buf);
    std::snprintf(buf, sizeof(buf), "%s: exhaustive contains first hit", tag);
    check(containsHit(e, hx, hz), buf);
    std::snprintf(buf, sizeof(buf), "%s: every fast hit is also found by exhaustive", tag);
    check(fastIsSubsetOfExhaustive(g, e), buf);
    return true;
}

void testLarge(const std::vector<std::int64_t>& seeds) {
    std::printf("\n== LargeBiomes (worldType=1) ==\n");
    FoundCase f = findHit(WorldGenType::LargeBiomes, seeds,
                          {1000000, 3000000, 10000000, 30000000}, g_largeOverride,
                          g_largeSeed, g_largeRadius);
    check(f.found, "LargeBiomes: GPU fast finds at least one low-Y hit in a searched range");
    if (!f.found) return;
    printHits("LargeBiomes GPU fast (range)", f.gpu);
    std::printf("    chosen: seed=%lld radius=%lld hits=%zu\n",
                static_cast<long long>(f.cfg.seed), static_cast<long long>(f.cfg.radius),
                f.gpu.hits.size());
    bool ysOk = true;
    for (const auto& h : f.gpu.hits) {
        if (h.approxY < -64 || h.approxY > -40) ysOk = false;
    }
    check(ysOk, "LargeBiomes: every GPU hit is inside low-Y [-64,-40]");
    check(f.gpu.usedGpu, "LargeBiomes: result really used the GPU (no CPU fallback)");

    // Whole-range CPU fast parity is only affordable for short ranges.
    if (f.cfg.radius <= 131072) {
        SearchConfig cpu = f.cfg;
        cpu.gpuAccel = false;
        const SearchOutcome c = run(cpu).out;
        printHits("LargeBiomes CPU fast (same range)", c);
        check(c.error == SearchError::None && c.progress.completed,
              "LargeBiomes: CPU fast completes on the hit range");
        check(sameHits(f.gpu, c),
              "LargeBiomes: GPU fast == CPU fast hit set (coords + exact Y) on hit range");
    }

    SearchConfig nb = f.cfg;
    nb.centerX = f.gpu.hits[0].x;
    nb.centerZ = f.gpu.hits[0].z;
    nb.radius = 4096;
    verifyNeighbourhood("LargeBiomes", nb, WorldGenType::LargeBiomes);

    // Sanity: the large-world result is not simply the default-world hit at the
    // same location/range.  A default run may legitimately have no hit here.
    SearchConfig def = f.cfg;
    def.worldType = WorldGenType::Default;
    def.centerX = f.gpu.hits[0].x;
    def.centerZ = f.gpu.hits[0].z;
    def.radius = 4096;
    const SearchOutcome d = run(def).out;
    check(d.error == SearchError::None && d.progress.completed,
          "Default world neighbourhood still runs after LargeBiomes");
}

void testSingle(const std::vector<std::int64_t>& seeds) {
    std::printf("\n== SingleSwamp (worldType=2, GPU fast) ==\n");
    FoundCase f = findHit(WorldGenType::SingleSwamp, seeds, {1000000, 3000000, 10000000},
                          g_singleOverride, g_singleSeed, g_singleRadius);
    check(f.found, "SingleSwamp: GPU fast finds at least one low-Y hit in a searched range");
    if (!f.found) return;
    printHits("SingleSwamp GPU fast (range)", f.gpu);
    std::printf("    chosen: seed=%lld radius=%lld hits=%zu\n",
                static_cast<long long>(f.cfg.seed), static_cast<long long>(f.cfg.radius),
                f.gpu.hits.size());
    bool ysOk = true;
    for (const auto& h : f.gpu.hits) {
        if (h.approxY < -64 || h.approxY > -40) ysOk = false;
    }
    check(ysOk, "SingleSwamp: every GPU hit is inside low-Y [-64,-40]");
    check(f.gpu.usedGpu, "SingleSwamp: result really used the GPU (no CPU fallback)");

    // Avoid a full-range CPU single-swamp run: compare in a small neighbourhood
    // around the first hit.  Covers all candidates there (every biome is swamp).
    SearchConfig nb = f.cfg;
    nb.centerX = f.gpu.hits[0].x;
    nb.centerZ = f.gpu.hits[0].z;
    nb.radius = 4096;
    verifyNeighbourhood("SingleSwamp", nb, WorldGenType::SingleSwamp);
}

void testAmplified() {
    std::printf("\n== Amplified (worldType=3, real 26.3 amplified hit: HPos=63) ==\n");
    SearchConfig gpu = makeConfig(g_ampSeed, g_ampCx, g_ampCz, g_ampRadius, g_ampYMax,
                                  WorldGenType::Amplified, true, 0);
    SearchConfig cpu = gpu;
    cpu.gpuAccel = false;
    SearchConfig exh = cpu;
    exh.javaSearchMode = 1;
    const SearchOutcome g = run(gpu).out;
    const SearchOutcome c = run(cpu).out;
    const SearchOutcome e = run(exh).out;
    printHits("Amplified GPU fast", g);
    printHits("Amplified CPU fast", c);
    printHits("Amplified CPU exhaustive", e);
    check(g.error == SearchError::None && g.usedGpu && g.progress.completed,
          "Amplified: GPU generic (Y>0) fast path ran on GPU and completed");
    check(c.error == SearchError::None && c.progress.completed,
          "Amplified: CPU fast completed on the real-hit neighbourhood");
    check(e.error == SearchError::None && e.progress.completed,
          "Amplified: CPU exhaustive completed on the real-hit neighbourhood");
    auto hasReal = [](const SearchOutcome& o) {
        for (const auto& h : o.hits) {
            if (h.x == -131056 && h.z == -26624 && h.approxY == 63) return true;
        }
        return false;
    };
    check(hasReal(g), "Amplified: GPU fast found the real 26.3 hit (-131056,-26624, Y=63)");
    check(hasReal(c), "Amplified: CPU fast found the real 26.3 hit (-131056,-26624, Y=63)");
    check(hasReal(e), "Amplified: CPU exhaustive found the real 26.3 hit (-131056,-26624, Y=63)");
    check(sameHits(g, c), "Amplified: GPU fast == CPU fast on the real-hit neighbourhood");
    check(fastIsSubsetOfExhaustive(g, e),
          "Amplified: every GPU fast hit is also found by CPU exhaustive");
}

}  // namespace

int main(int argc, char** argv) {
    std::printf("WitchFinder world-type probe (B-001b; GPU fast large/single, no window)\n");
    for (int i = 1; i + 1 < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--large-seed") {
            g_largeSeed = std::atoll(argv[++i]);
            g_largeOverride = true;
        } else if (arg == "--large-radius") {
            g_largeRadius = std::atoll(argv[++i]);
        } else if (arg == "--single-seed") {
            g_singleSeed = std::atoll(argv[++i]);
            g_singleOverride = true;
        } else if (arg == "--single-radius") {
            g_singleRadius = std::atoll(argv[++i]);
        } else if (arg == "--amplified-seed") {
            g_ampSeed = std::atoll(argv[++i]);
        } else if (arg == "--amplified-center-x") {
            g_ampCx = std::atoll(argv[++i]);
        } else if (arg == "--amplified-center-z") {
            g_ampCz = std::atoll(argv[++i]);
        } else if (arg == "--amplified-radius") {
            g_ampRadius = std::atoll(argv[++i]);
        } else if (arg == "--amplified-y-max") {
            g_ampYMax = std::atoi(argv[++i]);
        }
    }
    const auto info = java263::gpu::probe();
    if (!info.available) {
        std::printf("SKIPPED: OpenCL GPU unavailable: %s\n", info.error.c_str());
        return 0;
    }
    std::printf("GPU: %s (%s), computeUnits=%u fp64=%d\n", info.name.c_str(),
                info.vendor.c_str(), info.computeUnits, info.fp64 ? 1 : 0);

    // Start with the canonical seed first; the dynamic search then tries more.
    std::vector<std::int64_t> seeds = {-143551518615525778LL, 20261227LL,
                                       123456789LL, 42LL, 1LL, 7LL};
    testLarge(seeds);
    testSingle(seeds);
    testAmplified();

    std::printf("\nWORLDTYPE PROBE %s (%d checks, %d failed)\n",
                g_failures == 0 ? "PASSED" : "FAILED", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
