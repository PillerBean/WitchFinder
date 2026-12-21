#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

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
};

using ProgressFn = std::function<void(std::int64_t done, std::int64_t total)>;

ScreenResult screenSwampHutCandidates(std::uint64_t seed,
                                      std::int64_t minGx, std::int64_t maxGx,
                                      std::int64_t minGz, std::int64_t maxGz,
                                      const std::atomic<bool>* cancelRequested,
                                      const ProgressFn& onProgress,
                                      bool applyEntranceFilter = true);

} // namespace witchfinder::java263::gpu
