#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "core/model/types.h"

namespace witchfinder::java263::gpu {

struct DeviceInfo {
    bool available = false;
    std::string name;
    std::string vendor;
    std::string driver;
    std::string deviceVersion;
    bool fp64 = false;
    unsigned computeUnits = 0;
    std::uint64_t globalMemoryBytes = 0;
    std::string error;
};

/// Probe the default OpenCL GPU (first platform, first GPU device).
DeviceInfo probe();
/// Lightweight probe without compiling kernels (for UI status/probing).
DeviceInfo probeDevice();

/// GPU fast-tier screening for Java 26.x swamp-hut candidates.
///
/// Runs the validated lossy fast filter on the GPU:
///   candidateChunk -> erosion gate -> full climate -> 9-leaf swamp decision
///   tree -> compact surviving indices -> dense high-y entrance probes
///   (y=40..60, thresholds from the 11 public refs) -> compact candidate
///   chunk centres (cx, cz).
///
/// Only the *entrance survivors* are returned.  The caller must still apply
/// PSL>=56, footprint-centre baseheight, exact start gate and exact HPos.
/// The semantics match fast prefilter mode only; exhaustive mode must never
/// use this function.  Returns ok=false with an error string when OpenCL is
/// unavailable or a kernel/buffer operation fails, so callers can fall back
/// to the CPU path.
/// World types: LargeBiomes uses the *_large climate pack; SingleSwamp skips
/// the biome gate; Amplified (26.3) uses the default climate pack, default
/// 1.30 erosion bound, default swamp tree and default entrance probes (only
/// its terrain density/PSL differ, which is handled by the finalizer APIs).
struct ScreenResult {
    bool ok = false;
    bool cancelled = false;
    std::string error;
    std::vector<std::pair<int, int>> candidates; ///< placement chunk centres
    std::int64_t scannedGrid = 0;
    std::int64_t totalGrid = 0;
    std::int64_t swampCount = 0;
    std::int64_t entranceCount = 0;
    double screenSeconds = 0.0;
    double swampKernelSeconds = 0.0;   ///< debug timing: swamp_indices + count readback
    double entranceKernelSeconds = 0.0; ///< debug timing: entrance_dense_collect + count readback
};

using ProgressFn = std::function<void(std::int64_t done, std::int64_t total)>;

ScreenResult screenSwampHutCandidates(std::uint64_t seed,
                                      std::int64_t minGx, std::int64_t maxGx,
                                      std::int64_t minGz, std::int64_t maxGz,
                                      const std::atomic<bool>* cancelRequested,
                                      const ProgressFn& onProgress,
                                      bool applyEntranceFilter = true,
                                      WorldGenType worldType = WorldGenType::Default);

/// Complete GPU finalizer APIs (all per-candidate finishing runs on the GPU;
/// the host only orchestrates buffers/filtering/sorting and reads small
/// integer result arrays).  A false `ok` means the GPU run failed; callers must
/// fail the search and must NOT fall back to a CPU search.

/// Exact PSL>=56 filter for entrance survivors (strict OpenCL program,
/// bit-identical to CPU d263_psl_get).  Amplified selects the
/// overworld_amplified PSL spline table and slideOverworld(true) parameters;
/// its climate input is the default pack.
struct PslFilterResult {
    bool ok = false;
    bool cancelled = false;
    std::string error;
    std::vector<std::pair<int, int>> candidates;
    std::int64_t inputCount = 0;
    double seconds = 0.0;
};
PslFilterResult pslFilterCandidates(
    std::uint64_t seed, const std::vector<std::pair<int, int>>& candidates,
    const std::atomic<bool>* cancelRequested = nullptr,
    WorldGenType worldType = WorldGenType::Default);

/// Exact gate263_baseheight for a batch of block columns (density final_col +
/// aquifer).  Result is first non-air y + 1, or -64.  Amplified selects the
/// amplified density spline tables, slideOverworld(true) (PSL and final) and
/// amplified depth in the aquifer exclusion test; noise packs stay default.
struct BaseheightBatchResult {
    bool ok = false;
    bool cancelled = false;
    std::string error;
    std::vector<int> baseheights;
    double seconds = 0.0;
};
BaseheightBatchResult baseheightColumns(
    std::uint64_t seed, const std::vector<std::pair<int, int>>& columns,
    const std::atomic<bool>* cancelRequested = nullptr,
    WorldGenType worldType = WorldGenType::Default);

/// Sound low-Y prefilter for the baseheight stage (strict-FP density program).
/// For each (cx, cz) candidate chunk it evaluates the exact single-y sample of
/// density_final_col at (footprint centre, probeY) - bit-identical to the
/// column value density_baseheight would read at that y - and sets pass[i] = 1
/// iff that value is <= 0.  With probeY = maxY + 17, every candidate that can
/// pass the baseheight low-Y filter (base <= maxY + 17, i.e. y=maxY+17 is AIR)
/// has column value <= 0, so pass is a superset of the baseheight passers:
/// filtering by it changes no baseheight/gate/hit outcome while skipping the
/// full 384-sample column for the rejected majority.
/// Amplified evaluates the same probe with the amplified density tables/slide.
struct FinalProbeResult {
    bool ok = false;
    bool cancelled = false;
    std::string error;
    std::vector<unsigned char> pass; ///< 1 = may pass the baseheight low-Y filter
    double seconds = 0.0;
};
FinalProbeResult finalDensityProbe(
    std::uint64_t seed, const std::vector<std::pair<int, int>>& candidates,
    int probeY, const std::atomic<bool>* cancelRequested = nullptr,
    WorldGenType worldType = WorldGenType::Default);

/// Exact RTree swamp gate for a batch of (chunk cx, cz, chunk-centre start_y)
/// points, using the version's exact tree and strict climate/depth sampling.
/// Amplified keeps the default climate pack, default RTree and the five
/// default climate fields, but 26.3 noise_settings/amplified.json sets the
/// climate depth to overworld_amplified/depth (offsetToDepth of the amplified
/// offset spline): the gate's sixth field uses the amplified table.
struct GatePoint {
    int cx = 0;
    int cz = 0;
    int startY = 0;
};
struct GateBatchResult {
    bool ok = false;
    bool cancelled = false;
    std::string error;
    std::vector<unsigned char> gate; ///< 1 = RTree winner is swamp
    double seconds = 0.0;
};
GateBatchResult gateCandidates(
    std::uint64_t seed, int versionId, const std::vector<GatePoint>& points,
    const std::atomic<bool>* cancelRequested = nullptr,
    WorldGenType worldType = WorldGenType::Default);

} // namespace witchfinder::java263::gpu
