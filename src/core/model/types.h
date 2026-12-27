#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace witchfinder {

constexpr const char* kAppVersion = "0.5.14";

/// Java-sized border used for both editions: Java's actual world border is at
/// +/-30,000,000 (user-facing range input limit). Bedrock searches are
/// capped far below this, but the same clipping keeps every query inside the
/// world. The square bounds are inclusive block coordinates.
constexpr int kWorldBorder = 30000000;
constexpr int kWorldRegionMin = -58594;
constexpr int kWorldRegionMax = 58593;

constexpr int kJavaMaxRadius = 30000000;      ///< user-facing input cap (blocks, half side)
constexpr int kBedrockMaxRadius = 2097152;    ///< user-facing input cap (blocks, half side)
constexpr int kDefaultRadius = 262144;        ///< half side; square side 524,289 blocks
constexpr int kDefaultBedrockSimDistance = 4;  // Bedrock's in-game default since 1.17.10
constexpr int kMinBedrockSimDistance = 4;
constexpr int kMaxBedrockSimDistance = 12;
/// GPU generic (Y max > 0) path enumerates every swamp candidate and runs the
/// exact 63-column baseheight finalizer; only small ranges are practical.
constexpr std::int64_t kGpuGenericMaxRegions = 20000;
/// Amplified (Y max > 0 is the normal case: terrain lies around y~63+): the
/// GPU generic path may cover the default 262144 radius (1,050,625 regions);
/// it is still capped and larger ranges are rejected up front.
constexpr std::int64_t kGpuGenericMaxRegionsAmplified = 2000000;

enum class Platform : int {
    Java = 0,
    Bedrock = 1,
};

/// Java world type for biome generation and search.  Bedrock only supports
/// Default (enforced by validateSearchConfig).
///   Default / LargeBiomes / SingleSwamp are B-001a/B-001b.
///   Amplified (B-001c) is a distinct world type: default biomes, amplified
///   terrain noise router (see density263 / GPU density kernels).
enum class WorldGenType : int {
    Default = 0,
    LargeBiomes = 1,   ///< cubiomes LARGE_BIOMES (4x climate/biome layout)
    SingleSwamp = 2,   ///< single biome: swamp (id 6) everywhere
    Amplified = 3,     ///< Java Amplified: default biomes, overworld_amplified terrain
};

/// Biome id of the only single-biome option exposed by WitchFinder.
constexpr int kSwampBiomeId = 6;

/// Maps a persisted/QML world-type integer to the enum; unknown values fall
/// back to Default instead of sampling an undefined layout.
inline WorldGenType worldGenTypeFromInt(int value) {
    switch (value) {
        case static_cast<int>(WorldGenType::LargeBiomes):
            return WorldGenType::LargeBiomes;
        case static_cast<int>(WorldGenType::SingleSwamp):
            return WorldGenType::SingleSwamp;
        case static_cast<int>(WorldGenType::Amplified):
            return WorldGenType::Amplified;
        default:
            return WorldGenType::Default;
    }
}

/// Search configuration shared by the core, the Qt bridge and tests.
///
/// The search area is a square centred on (centerX, centerZ) with half-side
/// `radius` blocks: |x-centerX| <= radius and |z-centerZ| <= radius, clipped
/// to the world border. Candidate swamp-hut structure origins are included
/// only when they fall inside that effective square.
struct SearchConfig {
    std::int64_t seed = 0;
    Platform platform = Platform::Java;
    int versionId = 6;                 ///< id from version_registry() (default: Java 26.4)
    /// Java only: 0 = default, 1 = LargeBiomes, 2 = SingleSwamp, 3 = Amplified.
    /// Bedrock searches must keep Default.
    WorldGenType worldType = WorldGenType::Default;
    std::int64_t centerX = 0;
    std::int64_t centerZ = 0;
    std::int64_t radius = kDefaultRadius;
    int lowYThreshold = -40;           ///< Java only
    int lowYMin = -64;                 ///< Java only; inclusive lower Y bound
    int maxResults = 10;               ///< Java only; 0 = unlimited display cap (after sorting)
    int javaSearchMode = 0;            ///< Java only: 0 = native fast, 1 = exhaustive (lossless pruning)
    int threads = 0;                   ///< 0 => hardware concurrency
    /// Java native fast only: run the complete search (prefilter + finalize)
    /// on the OpenCL GPU.  This is a hard commitment: unavailable/unsupported
    /// configurations must be rejected before start and a GPU failure must not
    /// silently fall back to CPU.  Invalid for Bedrock and exhaustive mode.
    bool gpuAccel = false;
    int bedrockSimDistance = kDefaultBedrockSimDistance;
};

struct BlockBounds {
    int minX = 0;
    int maxX = -1;
    int minZ = 0;
    int maxZ = -1;

    bool valid() const { return minX <= maxX && minZ <= maxZ; }
    std::int64_t width() const { return valid() ? static_cast<std::int64_t>(maxX) - minX + 1 : 0; }
    std::int64_t height() const { return valid() ? static_cast<std::int64_t>(maxZ) - minZ + 1 : 0; }
};

struct SearchHit {
    /// Java low-Y mode: native exact footprint average height (HPos) for every
    /// Java group.  Bedrock coverage uses its own estimate/model.
    int approxY = 0;
    int x = 0;
    int z = 0;
    /// Java 26.3 native exact path only: conservative early-structure risk
    /// bits from java263::HutPrediction::earlyRiskFlags (0 otherwise).
    std::uint32_t earlyRiskFlags = 0;
    /// True when a flagged early structure/Beardifier could change this hit's
    /// HPos (java263::HutPrediction::hposRisk()).
    bool hposRisk = false;
};

struct BedrockHut {
    int x = 0;
    int z = 0;
};

/// Single best Bedrock coverage plan (the UI intentionally exposes one plan;
/// richer top-N output is left for a later milestone).
struct BedrockCoverage {
    bool valid = false;
    int count = 0;
    int centerX = 0;                  ///< suggested AFK center (block coords)
    int centerZ = 0;
    std::vector<BedrockHut> huts;     ///< covered swamp-hut structure origins
    int totalHuts = 0;                ///< swamp huts found in the search square
    int innerRadius = 24;
    int outerRadius = 0;              ///< effective Euclidean spawn-shell radius
    int simDistance = kDefaultBedrockSimDistance;
    int chunkTaxicabLimit = 0;        ///< 0 = no chunk taxicab constraint
    bool legacySpawn = false;         ///< version < 1.18: fixed 24..54, D ignored
};

struct SearchProgress {
    std::int64_t processedRegions = 0;
    std::int64_t totalRegions = 0;
    int hits = 0;                     ///< Java hits (threshold) or Bedrock swamp huts found
    bool completed = false;
    bool cancelled = false;
    bool coveragePhase = false;       ///< Bedrock: region scan done, solving coverage
};

enum class SearchError {
    None = 0,
    InitializationFailed = 1,
    InternalError = 2,
    InvalidConfiguration = 3,
    GpuUnavailable = 4,                ///< GPU search requested but no usable OpenCL device/preflight
    GpuFailure = 5,                    ///< GPU search started but failed; CPU fallback is forbidden
};

struct SearchOutcome {
    SearchConfig config;
    std::vector<SearchHit> hits;      ///< Java only (sorted by Y, x, z; Y exact for supported groups)
    BedrockCoverage coverage;         ///< Bedrock only
    SearchProgress progress;
    SearchError error = SearchError::None;
    std::string errorDetail;          ///< optional technical detail (e.g. GPU failure stage)
    bool cancelled = false;
    /// True only when the complete Java fast search (prefilter + finalize) ran
    /// on the OpenCL GPU and succeeded.  Never set for a CPU fallback.
    bool usedGpu = false;
    double elapsedSeconds = 0.0;
};

SearchConfig defaultSearchConfig();
int radiusMaxForPlatform(Platform platform);
int simDistanceForConfig(const SearchConfig& config);

/// Computes the effective, world-border-clipped square for `config`.
BlockBounds effectiveSearchBounds(const SearchConfig& config);

/// Region range (inclusive) whose 512-block regions intersect `bounds`.
void computeRegionBounds(const BlockBounds& bounds, int& minX, int& maxX, int& minZ, int& maxZ);

std::int64_t countRegions(const BlockBounds& bounds);
std::int64_t regionCount(const SearchConfig& config);

bool validateSearchConfig(const SearchConfig& config, std::string* reason = nullptr);

std::string tpCommand(const SearchHit& hit);
bool parseSeed(const std::string& text, std::int64_t& out);
bool parseBlockInt(const std::string& text, std::int64_t& out);

}  // namespace witchfinder
