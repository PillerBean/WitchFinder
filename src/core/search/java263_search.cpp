#ifdef _MSC_VER
#define _CRT_SECURE_NO_WARNINGS
#endif

#include "core/search/java263_search.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "core/worldgen/java263/java263_predictor.h"
#include "core/gpu/java263_opencl.h"
extern "C" {
#include "core/worldgen/java263/density263.h"
#include "core/worldgen/java263/gate263.h"
#include "core/worldgen/java263/height263.h"
#include "core/worldgen/java263/rng.h"
}

namespace witchfinder {
namespace {

using Clock = std::chrono::steady_clock;

// Amplified generic (Y max > 0) GPU path: swamp screen + baseheight/gate/HPos
// pipeline (no entrance/PSL low-Y proxy).  Its cost scales with the ~1.4%
// swamp candidates, not with the region count, and Amplified typically needs
// Y max >= 63 (terrain at/above sea level), so allow the common +/-262144 range
// (1,050,625 regions) up to ~2M regions; the full map (13.7B) is still
// rejected up front.  Other world types keep kGpuGenericMaxRegions (20k).
// NOTE this generic path keeps the pre-existing HPos proxy: the mean of the
// 63 pre-carver `gate263_baseheight` columns, not CPU's generation-time
// heights (carver/surface/fluid spread).  It is therefore lossy by ~1 at the
// sea-level boundary (measured r262144 yMax=63: GPU 5207 vs CPU 5222, 15
// chunks HPos 63<->64; r4096 real-hit neighbourhood exact 8==8==8).
// (kGpuGenericMaxRegionsAmplified is shared with QmlBridge via types.h.)
// Hard safety cap on the actual generic-path swamp candidates for Amplified
// (r262144 is ~14k).  Exceeding it is an explicit GPU error, never truncation.
constexpr std::size_t kGpuGenericMaxCandidatesAmplified = 100000;

std::int64_t javaFloorDiv64(std::int64_t a, std::int64_t b) {
    std::int64_t q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) --q;
    return q;
}

int resolveJavaThreadCount(int requested, std::int64_t total) {
    unsigned hw = std::thread::hardware_concurrency();
    if (hw == 0) hw = 1;
    int count = requested > 0 ? std::min(requested, static_cast<int>(hw))
                              : static_cast<int>(hw);
    count = std::min(count, 24);
    count = static_cast<int>(std::min<std::int64_t>(
        std::max(1, count), std::max<std::int64_t>(1, total)));
    return std::max(1, count);
}

// Parallel Java native search.  Each worker owns a thread-local gate/density/
// aquifer/carver/noise state and its own java263_ctx (see wf_tls.h).  The gx
// row range is split into more contiguous bands than workers and workers claim
// bands dynamically from a shared counter: prefilter cost is spatially uneven
// (and a hit band also carries the serial exact finalization), so a static
// one-band-per-worker split leaves workers waiting on the slowest band.  Each
// band is still a full searchSwampHutExactVersion call with the old per-band
// semantics; results are merged and sorted at the end exactly as before, so
// the returned hit set/order stays deterministic.  Progress is reported
// serially from the calling thread; cancellation is polled every ~20 ms and
// by every worker per region.
java263::ExactSearchResult searchNativeParallel(
    std::uint64_t seed, std::int64_t minX, std::int64_t maxX,
    std::int64_t minZ, std::int64_t maxZ, int maxY, int versionId,
    bool certifiedOnly, int minY, int prefilterMode, int threadCount,
    const std::atomic<bool>* cancelRequested,
    const std::function<void(std::int64_t, std::int64_t)>& onProgress,
    std::atomic<int>* liveHits, WorldGenType worldType) {
    const std::int64_t minCx = javaFloorDiv64(minX, 16);
    const std::int64_t maxCx = javaFloorDiv64(maxX, 16);
    const std::int64_t minCz = javaFloorDiv64(minZ, 16);
    const std::int64_t maxCz = javaFloorDiv64(maxZ, 16);
    const std::int64_t minGx = javaFloorDiv64(minCx, 32);
    const std::int64_t maxGx = javaFloorDiv64(maxCx, 32);
    const std::int64_t minGz = javaFloorDiv64(minCz, 32);
    const std::int64_t maxGz = javaFloorDiv64(maxCz, 32);
    const std::int64_t gxCount = maxGx - minGx + 1;
    const std::int64_t gzCount = maxGz - minGz + 1;
    const std::int64_t totalGrid = gxCount * gzCount;
    const int workers = static_cast<int>(std::min<std::int64_t>(
        std::max(1, threadCount), std::max<std::int64_t>(1, gxCount)));
    if (workers <= 1 || totalGrid < 512) {
        return java263::searchSwampHutExactVersion(
            seed, minX, maxX, minZ, maxZ, maxY, versionId, certifiedOnly,
            minY, prefilterMode, cancelRequested, onProgress, liveHits, worldType);
    }

    // Bands per worker.  8 gives good tail granularity on both the default
    // (1025-row) and larger grids without measurable per-band overhead (the
    // per-band java263_ctx is a lazy calloc, only touched for a hit band);
    // WF_CPU_BANDS=1 reproduces the old one-band-per-worker static split.
    int bandFactor = 8;
    if (const char* bandEnv = std::getenv("WF_CPU_BANDS")) {
        const int v = std::atoi(bandEnv);
        if (v >= 1 && v <= 32) bandFactor = v;
    }
    std::int64_t bandCount = static_cast<std::int64_t>(workers) * bandFactor;
    if (bandCount > gxCount) bandCount = gxCount;
    if (bandCount < 1) bandCount = 1;

    std::unique_ptr<std::atomic<std::int64_t>[]> done(
        new std::atomic<std::int64_t>[workers]);
    for (int i = 0; i < workers; ++i) done[i].store(0, std::memory_order_relaxed);
    std::atomic<int> active{0};
    std::atomic<bool> stop{false};
    std::atomic<std::int64_t> nextBand{0};
    std::vector<java263::ExactSearchResult> parts(static_cast<std::size_t>(workers));
    std::vector<std::exception_ptr> errors(static_cast<std::size_t>(workers));
    std::vector<std::thread> threads;
    threads.reserve(static_cast<std::size_t>(workers));
    for (int w = 0; w < workers; ++w) {
        active.fetch_add(1, std::memory_order_acq_rel);
        try {
            threads.emplace_back([&, w]() {
                try {
                    auto& acc = parts[static_cast<std::size_t>(w)];
                    std::int64_t baseDone = 0;
                    for (;;) {
                        if (stop.load(std::memory_order_relaxed)) break;
                        const std::int64_t b = nextBand.fetch_add(1, std::memory_order_relaxed);
                        if (b >= bandCount) break;
                        const std::int64_t rowBegin = minGx + (gxCount * b) / bandCount;
                        const std::int64_t rowEnd = minGx + (gxCount * (b + 1)) / bandCount - 1;
                        if (rowBegin > rowEnd) continue;
                        const std::int64_t bandMinX = std::max(minX, rowBegin * 512LL);
                        const std::int64_t bandMaxX = std::min(maxX, rowEnd * 512LL + 511LL);
                        java263::ExactSearchResult part =
                            java263::searchSwampHutExactVersion(
                                seed, bandMinX, bandMaxX, minZ, maxZ, maxY,
                                versionId, certifiedOnly, minY, prefilterMode, &stop,
                                [&, w, baseDone](std::int64_t d, std::int64_t) {
                                    done[w].store(baseDone + d, std::memory_order_relaxed);
                                },
                                liveHits, worldType);
                        acc.candidates += part.candidates;
                        acc.gatePasses += part.gatePasses;
                        acc.processed += part.processed;
                        acc.cancelled = acc.cancelled || part.cancelled;
                        acc.hits.insert(acc.hits.end(), part.hits.begin(), part.hits.end());
                        baseDone += part.processed;
                        done[w].store(baseDone, std::memory_order_relaxed);
                        if (part.cancelled) {
                            stop.store(true, std::memory_order_relaxed);
                            break;
                        }
                    }
                } catch (...) {
                    errors[static_cast<std::size_t>(w)] = std::current_exception();
                    stop.store(true, std::memory_order_relaxed);
                }
                active.fetch_sub(1, std::memory_order_acq_rel);
            });
        } catch (...) {
            active.fetch_sub(1, std::memory_order_acq_rel);
            stop.store(true, std::memory_order_relaxed);
            break;
        }
    }
    if (threads.empty()) {
        return java263::searchSwampHutExactVersion(
            seed, minX, maxX, minZ, maxZ, maxY, versionId, certifiedOnly,
            minY, prefilterMode, cancelRequested, onProgress, liveHits, worldType);
    }

    std::exception_ptr callbackError;
    auto lastReport = Clock::now();
    std::int64_t lastDone = -1;
    for (;;) {
        if (cancelRequested && cancelRequested->load(std::memory_order_relaxed))
            stop.store(true, std::memory_order_relaxed);
        const int activeNow = active.load(std::memory_order_acquire);
        std::int64_t sumDone = 0;
        for (int w = 0; w < workers; ++w)
            sumDone += done[w].load(std::memory_order_relaxed);
        const bool finished = activeNow == 0;
        const auto now = Clock::now();
        const auto sinceReport = std::chrono::duration_cast<std::chrono::milliseconds>(
            now - lastReport).count();
        if (onProgress && (finished || (sinceReport >= 100 && sumDone != lastDone))) {
            lastReport = now;
            lastDone = sumDone;
            try {
                onProgress(std::min(sumDone, totalGrid), totalGrid);
            } catch (...) {
                callbackError = std::current_exception();
                stop.store(true, std::memory_order_relaxed);
            }
        }
        if (finished) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    for (auto& t : threads) t.join();
    if (callbackError) std::rethrow_exception(callbackError);
    for (auto& e : errors) if (e) std::rethrow_exception(e);

    java263::ExactSearchResult result;
    result.total = totalGrid;
    for (auto& part : parts) {
        result.candidates += part.candidates;
        result.gatePasses += part.gatePasses;
        result.processed += part.processed;
        result.cancelled = result.cancelled || part.cancelled;
        result.hits.insert(result.hits.end(), part.hits.begin(), part.hits.end());
    }
    if (stop.load(std::memory_order_relaxed) && result.processed < totalGrid)
        result.cancelled = true;
    std::sort(result.hits.begin(), result.hits.end(),
              [](const java263::HutPrediction& a, const java263::HutPrediction& b) {
                  if (a.hpos != b.hpos) return a.hpos < b.hpos;
                  if (a.x0 != b.x0) return a.x0 < b.x0;
                  return a.z0 < b.z0;
              });
    return result;
}

// Pure-GPU Java fast-tier search.  The OpenCL path now covers both the
// prefilter and the finishing stages; CPU only orchestrates buffers and
// small integer arrays (sorting/truncation).  There is no CPU fallback:
// any GPU error sets gpuOk=false and the caller fails the job.
struct GpuFootprint {
    int x0 = 0, z0 = 0, x1 = 0, z1 = 0, bx = 0, bz = 0, ori = 0;
};

GpuFootprint gpuFootprint(std::uint64_t seed, int cx, int cz) {
    GpuFootprint f;
    lysh_lcg r;
    lysh_lcg_set_seed(&r, seed);
    const std::uint64_t a = lysh_lcg_next_long(&r);
    const std::uint64_t b = lysh_lcg_next_long(&r);
    const std::uint64_t s = a * static_cast<std::uint64_t>(static_cast<std::int64_t>(cx)) ^
                            b * static_cast<std::uint64_t>(static_cast<std::int64_t>(cz)) ^ seed;
    lysh_lcg_set_seed(&r, s);
    f.ori = lysh_lcg_next_int_bound(&r, 4);
    const bool wide = f.ori == 1 || f.ori == 3;
    f.x0 = cx * 16;
    f.z0 = cz * 16;
    f.x1 = f.x0 + (wide ? 8 : 6);
    f.z1 = f.z0 + (wide ? 6 : 8);
    f.bx = (f.x0 + f.x1) / 2;
    f.bz = (f.z0 + f.z1) / 2;
    return f;
}

java263::ExactSearchResult searchNativeGpu(
    std::uint64_t seed, std::int64_t minX, std::int64_t maxX,
    std::int64_t minZ, std::int64_t maxZ, int maxY, int versionId,
    int minY, int threadCount, const std::atomic<bool>* cancelRequested,
    const std::function<void(std::int64_t, std::int64_t)>& onProgress,
    std::atomic<int>* liveHits,
    WorldGenType worldType,
    bool* gpuOk, std::string* gpuError) {
    (void)threadCount;
    *gpuOk = false;
    if (gpuError) gpuError->clear();
    if (const char* forceFail = std::getenv("WF_GPU_FORCE_FAIL");
        forceFail && forceFail[0] != '\0' && forceFail[0] != '0') {
        // QA failure injection: a selected GPU search must fail, never fall
        // back to the CPU search path.
        if (gpuError) *gpuError = "forced GPU failure (WF_GPU_FORCE_FAIL)";
        return java263::ExactSearchResult{};
    }
    java263::ExactSearchResult result;
    const int tree = java263::gateTreeForVersion(versionId);
    if (tree < 0) {
        if (gpuError) *gpuError = "unsupported version tree";
        return result;
    }
    const std::int64_t minCx = javaFloorDiv64(minX, 16);
    const std::int64_t maxCx = javaFloorDiv64(maxX, 16);
    const std::int64_t minCz = javaFloorDiv64(minZ, 16);
    const std::int64_t maxCz = javaFloorDiv64(maxZ, 16);
    const std::int64_t minGx = javaFloorDiv64(minCx, 32);
    const std::int64_t maxGx = javaFloorDiv64(maxCx, 32);
    const std::int64_t minGz = javaFloorDiv64(minCz, 32);
    const std::int64_t maxGz = javaFloorDiv64(maxCz, 32);
    const std::int64_t gxCount = maxGx - minGx + 1;
    const std::int64_t gzCount = maxGz - minGz + 1;
    const std::int64_t totalGrid = gxCount * gzCount;
    result.total = totalGrid;
    result.candidates = totalGrid;

    // The old 32-band split existed to overlap GPU scanning with CPU
    // post-processing.  v0.5.3+ has no CPU post, and a single GPU pass avoids
    // repeated per-band setup/sync; WF_GPU_BANDS remains as a tuning override.
    int bands = 1;
    if (const char* bandEnv = std::getenv("WF_GPU_BANDS")) {
        const int v = std::atoi(bandEnv);
        if (v >= 1 && v <= 64) bands = v;
    }
    // Y max <= 0 uses the validated entrance low-Y prefilter + exact PSL>=56.
    // Y max > 0 is the generic swamp path: no entrance/PSL proxy, every
    // swamp candidate is finished by the exact baseheight/gate/HPOS-mean
    // pipeline (practical only for small ranges; the bridge blocks large Y>0
    // GPU ranges up-front instead of falling back).
    const bool useEntranceFilter = maxY <= 0;
    // worldType is forwarded unchanged to every GPU stage.  Amplified (3)
    // therefore keeps the default climate/entrance screen and the default
    // RTree/tree plus five default climate fields, while pslFilterCandidates /
    // finalDensityProbe / baseheightColumns switch to the amplified density &
    // PSL tables and slideOverworld(true); the RTree gate's depth field also
    // uses the amplified offset spline (overworld_amplified/depth).  The low-Y
    // entrance/PSL/probe prefilters remain lossy for Amplified (larger terrain
    // relief): the GPU fast tier is not a certification of recall and needs
    // real-game oracle validation.
    const auto started = Clock::now();
    double rawScreenSeconds = 0.0;
    double pslSeconds = 0.0;
    double screenSwampSeconds = 0.0;
    double screenEntranceSeconds = 0.0;
    std::int64_t rawSwamp = 0;
    std::int64_t rawEntrance = 0;
    std::int64_t pslPassTotal = 0;
    std::int64_t basePassTotal = 0;
    std::int64_t gatePassTotal = 0;
    std::int64_t scannedBase = 0;
    bool cancelled = false;

    // ---- 1. GPU prefilter (swamp -> entrance) ----
    std::vector<std::pair<int, int>> entranceCands;
    for (int band = 0; band < bands; ++band) {
        const std::int64_t bandMinGz = minGz + (gzCount * band) / bands;
        const std::int64_t bandMaxGz = minGz + (gzCount * (band + 1)) / bands - 1;
        if (bandMinGz > bandMaxGz) continue;
        if (cancelRequested && cancelRequested->load(std::memory_order_relaxed)) {
            cancelled = true;
            break;
        }
        auto screen = java263::gpu::screenSwampHutCandidates(
            seed, minGx, maxGx, bandMinGz, bandMaxGz, cancelRequested,
            [&](std::int64_t done, std::int64_t) {
                result.processed = std::min(scannedBase + done, totalGrid);
                if (onProgress) onProgress(result.processed, totalGrid);
            },
            useEntranceFilter, worldType);
        if (!screen.ok) {
            if (gpuError)
                *gpuError = "GPU prefilter failed: " +
                            (screen.error.empty() ? std::string("OpenCL error") : screen.error);
            return result;
        }
        rawScreenSeconds += screen.screenSeconds;
        screenSwampSeconds += screen.swampKernelSeconds;
        screenEntranceSeconds += screen.entranceKernelSeconds;
        rawSwamp += screen.swampCount;
        rawEntrance += screen.entranceCount;
        scannedBase += screen.scannedGrid;
        result.processed = scannedBase;
        if (screen.cancelled) cancelled = true;
        if (cancelled) break;
        entranceCands.reserve(entranceCands.size() + screen.candidates.size());
        for (const auto& c : screen.candidates) {
            const std::int64_t ox = static_cast<std::int64_t>(c.first) * 16;
            const std::int64_t oz = static_cast<std::int64_t>(c.second) * 16;
            if (c.first < minCx || c.first > maxCx || c.second < minCz || c.second > maxCz)
                continue;
            if (ox < minX || ox > maxX || oz < minZ || oz > maxZ) continue;
            entranceCands.push_back(c);
        }
    }
    result.processed = cancelled ? std::min(scannedBase, totalGrid) : totalGrid;
    if (cancelled) {
        result.cancelled = true;
        *gpuOk = true;
        return result;
    }
    if (!useEntranceFilter && worldType == WorldGenType::Amplified &&
        entranceCands.size() > kGpuGenericMaxCandidatesAmplified) {
        if (gpuError)
            *gpuError = "GPU generic path: " + std::to_string(entranceCands.size()) +
                        " amplified swamp candidates exceed limit " +
                        std::to_string(kGpuGenericMaxCandidatesAmplified);
        return result;
    }

    // ---- 2. GPU PSL>=56 filter (Y max <= 0) ----
    std::vector<std::pair<int, int>> cands;
    std::int64_t pslPasses = 0;
    if (useEntranceFilter) {
        auto psl = java263::gpu::pslFilterCandidates(seed, entranceCands, cancelRequested,
                                                     worldType);
        if (psl.cancelled) {
            result.cancelled = true;
            *gpuOk = true;
            return result;
        }
        if (!psl.ok) {
            if (gpuError) *gpuError = "GPU PSL filter failed: " + psl.error;
            return result;
        }
        pslPasses = static_cast<std::int64_t>(psl.candidates.size());
        pslPassTotal = pslPasses;
        pslSeconds = psl.seconds;
        cands = std::move(psl.candidates);
    } else {
        cands = std::move(entranceCands);
    }

    // ---- 2b. Sound low-Y probe before the exact baseheight columns ----
    // The baseheight low-Y filter below keeps startY = base-1 <= maxY+16, i.e.
    // base <= maxY+17.  A candidate can only satisfy that when the exact
    // density_final_col value at (footprint centre, maxY+17) is <= 0 (a
    // positive density makes compute_substance return SOLID at that y, so
    // base >= maxY+18 and the filter rejects it).  The strict-FP GPU probe
    // samples exactly that column value, so its pass set is a superset of the
    // baseheight passers: filtering by it only skips columns that the
    // baseheight stage would have rejected.  It therefore leaves base/gate/
    // hits unchanged while avoiding ~99% of the 384-sample columns.
    std::int64_t probePassTotal = -1;
    std::int64_t probeInTotal = 0;
    double probeSeconds = 0.0;
    if (useEntranceFilter && !cands.empty()) {
        const int probeY = maxY + 17;
        if (probeY >= -64 && probeY <= 319) {
            auto probe = java263::gpu::finalDensityProbe(seed, cands, probeY, cancelRequested,
                                                         worldType);
            if (probe.cancelled) {
                result.cancelled = true;
                *gpuOk = true;
                return result;
            }
            if (!probe.ok) {
                if (gpuError)
                    *gpuError = "GPU final-density low-Y probe failed: " + probe.error;
                return result;
            }
            if (probe.pass.size() != cands.size()) {
                if (gpuError) *gpuError = "GPU final-density low-Y probe result size mismatch";
                return result;
            }
            probeInTotal = static_cast<std::int64_t>(cands.size());
            std::vector<std::pair<int, int>> probed;
            probed.reserve(cands.size());
            for (std::size_t i = 0; i < cands.size(); ++i) {
                if (probe.pass[i]) probed.push_back(cands[i]);
            }
            probePassTotal = static_cast<std::int64_t>(probed.size());
            probeSeconds = probe.seconds;
            cands.swap(probed);
            if (std::getenv("WF_GPU_DEBUG")) {
                std::fprintf(stderr,
                             "gpu-opt: probeY=%d probeIn=%lld probePass=%lld probeSec=%.3f\n",
                             probeY, static_cast<long long>(probeInTotal),
                             static_cast<long long>(probePassTotal), probeSeconds);
            }
        }
    }

    // ---- 3. Exact GPU baseheight at footprint centres; low-Y filter ----
    struct CandidateInfo {
        int cx = 0, cz = 0;
        GpuFootprint fp;
    };
    std::vector<CandidateInfo> infos;
    infos.reserve(cands.size());
    std::vector<std::pair<int, int>> footCols;
    footCols.reserve(cands.size());
    for (const auto& c : cands) {
        CandidateInfo ci;
        ci.cx = c.first;
        ci.cz = c.second;
        ci.fp = gpuFootprint(seed, c.first, c.second);
        footCols.emplace_back(ci.fp.bx, ci.fp.bz);
        infos.push_back(ci);
    }
    cands.clear();
    cands.shrink_to_fit();
    if (footCols.empty()) {
        result.processed = totalGrid;
        if (onProgress) onProgress(totalGrid, totalGrid);
        if (std::getenv("WF_GPU_DEBUG")) {
            const double totalSec = std::chrono::duration<double>(Clock::now() - started).count();
            std::fprintf(stderr,
                         "gpu-pipeline: worldType=%d total=%.2fs rawScreen=%.2fs scanned=%lld swamp=%lld "
                         "entrance=%lld psl=%lld base=%lld gate=%lld hits=%zu cancelled=0\n",
                         (int)worldType, totalSec, rawScreenSeconds,
                         static_cast<long long>(scannedBase),
                         static_cast<long long>(rawSwamp), static_cast<long long>(rawEntrance),
                         static_cast<long long>(pslPasses), 0LL, 0LL, result.hits.size());
        }
        *gpuOk = true;
        return result;
    }
    auto footBase = java263::gpu::baseheightColumns(seed, footCols, cancelRequested, worldType);
    if (footBase.cancelled) {
        result.cancelled = true;
        *gpuOk = true;
        return result;
    }
    if (!footBase.ok) {
        if (gpuError) *gpuError = "GPU baseheight (footprint filter) failed: " + footBase.error;
        return result;
    }
    if (footBase.baseheights.size() != footCols.size()) {
        if (gpuError) *gpuError = "GPU baseheight result size mismatch";
        return result;
    }
    std::vector<int> survivors;
    survivors.reserve(infos.size() / 64 + 16);
    for (std::size_t i = 0; i < infos.size(); ++i) {
        const int startY = footBase.baseheights[i] - 1;
        if (startY > maxY + 16) continue;
        survivors.push_back(static_cast<int>(i));
    }
    basePassTotal = static_cast<std::int64_t>(survivors.size());

    // ---- 4. Exact GPU baseheight: chunk-centre only (gate before 63 columns) ----
    // Gate needs only the chunk-centre start_y.  Computing the 63 footprint
    // columns only for gate survivors avoids ~half of the final baseheight
    // work on full-map runs (850 -> 435 gate passers).
    std::vector<std::pair<int, int>> centerCols;
    centerCols.reserve(survivors.size());
    for (int si : survivors) {
        const auto& info = infos[static_cast<std::size_t>(si)];
        centerCols.emplace_back(info.cx * 16 + 8, info.cz * 16 + 8);
    }
    auto centerBase =
        java263::gpu::baseheightColumns(seed, centerCols, cancelRequested, worldType);
    if (centerBase.cancelled) {
        result.cancelled = true;
        *gpuOk = true;
        return result;
    }
    if (!centerBase.ok) {
        if (gpuError) *gpuError = "GPU baseheight (chunk centre) failed: " + centerBase.error;
        return result;
    }
    if (centerBase.baseheights.size() != centerCols.size()) {
        if (gpuError) *gpuError = "GPU chunk-centre baseheight result size mismatch";
        return result;
    }

    // ---- 5. Exact GPU RTree start gate (chunk-centre start_y) ----
    std::vector<java263::gpu::GatePoint> gatePts;
    gatePts.reserve(survivors.size());
    for (std::size_t j = 0; j < survivors.size(); ++j) {
        const auto& info = infos[static_cast<std::size_t>(survivors[j])];
        java263::gpu::GatePoint gp;
        gp.cx = info.cx;
        gp.cz = info.cz;
        gp.startY = centerBase.baseheights[j] - 1;
        gatePts.push_back(gp);
    }
    auto gate =
        java263::gpu::gateCandidates(seed, versionId, gatePts, cancelRequested, worldType);
    if (gate.cancelled) {
        result.cancelled = true;
        *gpuOk = true;
        return result;
    }
    if (!gate.ok) {
        if (gpuError) *gpuError = "GPU RTree gate failed: " + gate.error;
        return result;
    }
    if (gate.gate.size() != gatePts.size()) {
        if (gpuError) *gpuError = "GPU gate result size mismatch";
        return result;
    }
    std::vector<int> gatePassers;
    gatePassers.reserve(survivors.size());
    for (std::size_t j = 0; j < survivors.size(); ++j) {
        if (gate.gate[j] != 0) gatePassers.push_back(static_cast<int>(j));
    }
    gatePassTotal = static_cast<std::int64_t>(gatePassers.size());

    // ---- 6. Exact GPU baseheight: 63 footprint columns for gate passers ----
    std::vector<std::pair<int, int>> footCols63;
    footCols63.reserve(gatePassers.size() * 63);
    for (int j : gatePassers) {
        const auto& info = infos[static_cast<std::size_t>(survivors[static_cast<std::size_t>(j)])];
        for (int z = info.fp.z0; z <= info.fp.z1; ++z)
            for (int x = info.fp.x0; x <= info.fp.x1; ++x)
                footCols63.emplace_back(x, z);
    }
    auto foot63Base =
        java263::gpu::baseheightColumns(seed, footCols63, cancelRequested, worldType);
    if (foot63Base.cancelled) {
        result.cancelled = true;
        *gpuOk = true;
        return result;
    }
    if (!foot63Base.ok) {
        if (gpuError) *gpuError = "GPU baseheight (63 footprint columns) failed: " + foot63Base.error;
        return result;
    }
    if (foot63Base.baseheights.size() != footCols63.size()) {
        if (gpuError) *gpuError = "GPU footprint baseheight result size mismatch";
        return result;
    }

    // ---- 7. Host orchestration: mean of 63 baseheight columns (~HPos) ----
    for (std::size_t g = 0; g < gatePassers.size(); ++g) {
        const int j = gatePassers[g];
        const auto& info = infos[static_cast<std::size_t>(survivors[static_cast<std::size_t>(j)])];
        int sum = 0;
        for (int k = 0; k < 63; ++k) sum += foot63Base.baseheights[g * 63 + k];
        const int mean = sum / 63; // C++ truncates toward zero like java263_mean_height
        if (mean < minY || mean > maxY) continue;
        java263::HutPrediction p;
        p.chunk_x = info.cx;
        p.chunk_z = info.cz;
        p.placement_candidate = true;
        p.gate_ok = true;
        p.start_y = centerBase.baseheights[j] - 1;
        p.orientation_index = info.fp.ori;
        p.wide_x = (info.fp.x1 - info.fp.x0) == 8;
        p.x0 = info.fp.x0;
        p.z0 = info.fp.z0;
        p.x1 = info.fp.x1;
        p.z1 = info.fp.z1;
        p.hpos = mean;
        p.bb_min_y = mean;
        p.bb_max_y = mean + 6;
        p.spawn_x0 = p.x0; p.spawn_y0 = p.bb_min_y; p.spawn_z0 = p.z0;
        p.spawn_x1 = p.x1; p.spawn_y1 = p.bb_max_y; p.spawn_z1 = p.z1;
        p.earlyRiskFlags = 0; // GPU fast tier does not evaluate CPU-only early-risk structures
        result.hits.push_back(p);
        // Hits are only known after the exact gate + 63-column HPos finish;
        // count each one as it is appended so progress reports it immediately.
        if (liveHits) liveHits->fetch_add(1, std::memory_order_relaxed);
    }
    result.gatePasses = gatePassTotal;
    result.processed = totalGrid;
    if (onProgress && !cancelled) onProgress(totalGrid, totalGrid);
    std::sort(result.hits.begin(), result.hits.end(),
              [](const java263::HutPrediction& a, const java263::HutPrediction& b) {
                  if (a.hpos != b.hpos) return a.hpos < b.hpos;
                  if (a.x0 != b.x0) return a.x0 < b.x0;
                  return a.z0 < b.z0;
              });
    if (std::getenv("WF_GPU_DEBUG")) {
        const double totalSec = std::chrono::duration<double>(Clock::now() - started).count();
        std::fprintf(stderr,
                     "gpu-pipeline: worldType=%d total=%.2fs rawScreen=%.2fs scanned=%lld swamp=%lld "
                     "entrance=%lld psl=%lld base=%lld gate=%lld hits=%zu "
                     "pslSec=%.3f footBH=%.3f finalBH=%.3f gateSec=%.3f "
                     "screenSwamp=%.2fs screenEntrance=%.2fs cancelled=0\n",
                     (int)worldType, totalSec, rawScreenSeconds,
                     static_cast<long long>(scannedBase),
                     static_cast<long long>(rawSwamp), static_cast<long long>(rawEntrance),
                     static_cast<long long>(pslPassTotal), static_cast<long long>(basePassTotal),
                     static_cast<long long>(gatePassTotal), result.hits.size(),
                     pslSeconds, footBase.seconds, centerBase.seconds + foot63Base.seconds,
                     gate.seconds, screenSwampSeconds, screenEntranceSeconds);
    }
    *gpuOk = true;
    return result;
}

} // namespace

SearchOutcome runJava263ExactSearch(const SearchConfig& config,
                                    const std::atomic<bool>* cancelRequested,
                                    const SearchProgressCallback& onProgress) {
    const auto started = Clock::now();
    SearchOutcome outcome;
    outcome.config = config;

    std::string reason;
    if (config.platform != Platform::Java ||
        !java263::versionProfileSupported(config.versionId) ||
        !validateSearchConfig(config, &reason)) {
        outcome.error = SearchError::InvalidConfiguration;
        outcome.progress.completed = false;
        outcome.elapsedSeconds = 0.0;
        return outcome;
    }

    const BlockBounds bounds = effectiveSearchBounds(config);
    const std::int64_t total = regionCount(config);
    outcome.progress.totalRegions = total;
    outcome.progress.processedRegions = 0;
    outcome.progress.hits = 0;
    outcome.progress.coveragePhase = false;

    try {
        if (onProgress) {
            SearchProgress p = outcome.progress;
            onProgress(p);
        }
    } catch (...) {
        outcome.error = SearchError::InternalError;
        outcome.elapsedSeconds = std::chrono::duration<double>(Clock::now() - started).count();
        return outcome;
    }

    if (!bounds.valid() || total <= 0) {
        outcome.progress.completed = true;
        outcome.elapsedSeconds = std::chrono::duration<double>(Clock::now() - started).count();
        try {
            if (onProgress) onProgress(outcome.progress);
        } catch (...) {
            outcome.error = SearchError::InternalError;
        }
        return outcome;
    }

    if (cancelRequested && cancelRequested->load()) {
        outcome.cancelled = true;
        outcome.progress.cancelled = true;
        outcome.elapsedSeconds = std::chrono::duration<double>(Clock::now() - started).count();
        try {
            if (onProgress) onProgress(outcome.progress);
        } catch (...) {
            outcome.error = SearchError::InternalError;
        }
        return outcome;
    }

    // Exhaustive mode is CPU-only; a retained GPU request only applies to the
    // native fast path.  It is never an error and never a GPU->CPU fallback.
    const bool gpuEligible = config.gpuAccel && config.javaSearchMode == 0;
    // QA-only override (same spirit as WF_GPU_CHUNK/WF_GPU_BANDS): lets a
    // measurement run lift the generic region cap without changing the
    // shipped default; unset/invalid keeps the production caps below.
    std::int64_t genericRegionCap =
        config.worldType == WorldGenType::Amplified ? kGpuGenericMaxRegionsAmplified
                                                    : kGpuGenericMaxRegions;
    if (const char* capEnv = std::getenv("WF_GPU_GENERIC_MAX_REGIONS")) {
        const long long v = std::atoll(capEnv);
        if (v > 0) genericRegionCap = static_cast<std::int64_t>(v);
    }
    if (gpuEligible && config.lowYThreshold > 0 &&
        total > genericRegionCap) {
        // Generic (Y max > 0) GPU finalization runs the 63-column baseheight
        // pipeline for every swamp candidate.  Amplified allows larger ranges
        // (candidate-bound; same pre-carver HPos proxy as the existing Y>0
        // generic path); other world types keep the small-range 20k limit.
        // This is rejected up-front, never downgraded to a CPU search.
        outcome.error = SearchError::InvalidConfiguration;
        outcome.errorDetail =
            config.worldType == WorldGenType::Amplified
                ? "GPU generic path (Y max > 0) for Amplified is limited to ranges up to ~2M regions (r~360k); use a smaller range or disable GPU"
                : "GPU generic path (Y max > 0) is limited to small ranges; use Y max <= 0 or disable GPU";
        outcome.elapsedSeconds = std::chrono::duration<double>(Clock::now() - started).count();
        return outcome;
    }

    java263::ExactSearchResult result;
    // Number of hits discovered so far by the running search (CPU workers and
    // GPU host finalizer both increment it immediately after appending a hit).
    // The progress adapter reports this instead of the not-yet-assigned
    // `result`, so in-flight callbacks see accurate, monotonic hit counts.
    std::atomic<int> liveHits{0};
    const int threadCount = resolveJavaThreadCount(config.threads, total);
    bool ranGpu = false;
    auto lastReport = Clock::now();
    std::string gpuError;
    try {
        auto progressAdapter = [&](std::int64_t done, std::int64_t totalGrid) {
            outcome.progress.processedRegions = done;
            outcome.progress.totalRegions = totalGrid;
            const auto now = Clock::now();
            if (onProgress && (done == totalGrid ||
                               std::chrono::duration_cast<std::chrono::milliseconds>(
                                   now - lastReport).count() >= 100)) {
                lastReport = now;
                const int live = liveHits.load(std::memory_order_relaxed);
                outcome.progress.hits = live;
                SearchProgress p = outcome.progress;
                p.hits = live;
                onProgress(p);
            }
        };
        if (gpuEligible) {
            // Safety net for direct API callers: if no complete OpenCL
            // preflight is available, reject the GPU request.  Never turn it
            // into a CPU search.
            const java263::gpu::DeviceInfo gpuInfo = java263::gpu::probe();
            if (!gpuInfo.available) {
                outcome.error = SearchError::GpuUnavailable;
                outcome.errorDetail = gpuInfo.error.empty()
                                          ? std::string("OpenCL GPU preflight failed")
                                          : gpuInfo.error;
                outcome.usedGpu = false;
                outcome.elapsedSeconds =
                    std::chrono::duration<double>(Clock::now() - started).count();
                outcome.progress.completed = false;
                try {
                    if (onProgress) onProgress(outcome.progress);
                } catch (...) {
                }
                return outcome;
            }
            bool gpuOk = false;
            result = searchNativeGpu(
                static_cast<std::uint64_t>(config.seed), bounds.minX, bounds.maxX,
                bounds.minZ, bounds.maxZ, config.lowYThreshold, config.versionId,
                config.lowYMin, threadCount, cancelRequested, progressAdapter,
                &liveHits, config.worldType, &gpuOk, &gpuError);
            if (!gpuOk) {
                // Hard GPU contract: a selected GPU search never falls back to
                // the CPU path.  Report failure and leave the job failed.
                outcome.error = SearchError::GpuFailure;
                outcome.errorDetail = gpuError;
                outcome.usedGpu = false;
                outcome.elapsedSeconds =
                    std::chrono::duration<double>(Clock::now() - started).count();
                outcome.progress.completed = false;
                try {
                    if (onProgress) onProgress(outcome.progress);
                } catch (...) {
                }
                return outcome;
            }
            ranGpu = true;
        } else {
            result = searchNativeParallel(
                static_cast<std::uint64_t>(config.seed), bounds.minX, bounds.maxX,
                bounds.minZ, bounds.maxZ, config.lowYThreshold, config.versionId,
                /*certifiedOnly=*/false, config.lowYMin,
                /*prefilterMode=*/config.javaSearchMode == 1 ? 1 : 2,
                threadCount, cancelRequested, progressAdapter, &liveHits, config.worldType);
        }
    } catch (...) {
        outcome.error = gpuEligible ? SearchError::GpuFailure : SearchError::InternalError;
        if (gpuEligible) outcome.errorDetail = "GPU search threw an exception";
        outcome.elapsedSeconds = std::chrono::duration<double>(Clock::now() - started).count();
        return outcome;
    }
    outcome.usedGpu = ranGpu;

    outcome.hits.reserve(result.hits.size());
    for (const auto& p : result.hits) {
        SearchHit hit{p.hpos, p.x0, p.z0};
        hit.earlyRiskFlags = p.earlyRiskFlags;
        hit.hposRisk = p.hposRisk();
        outcome.hits.push_back(hit);
    }
    std::sort(outcome.hits.begin(), outcome.hits.end(),
              [](const SearchHit& a, const SearchHit& b) {
                  if (a.approxY != b.approxY) return a.approxY < b.approxY;
                  if (a.x != b.x) return a.x < b.x;
                  return a.z < b.z;
              });

    outcome.progress.processedRegions = result.cancelled ? std::min(result.processed, total) : total;
    const int totalHits = static_cast<int>(outcome.hits.size());
    outcome.progress.hits = totalHits;
    if (config.maxResults > 0 &&
        outcome.hits.size() > static_cast<std::size_t>(config.maxResults))
        outcome.hits.resize(static_cast<std::size_t>(config.maxResults));
    outcome.cancelled = result.cancelled;
    outcome.progress.cancelled = result.cancelled;
    outcome.progress.completed = !result.cancelled;
    outcome.elapsedSeconds = std::chrono::duration<double>(Clock::now() - started).count();

    try {
        if (onProgress) onProgress(outcome.progress);
    } catch (...) {
        outcome.error = SearchError::InternalError;
    }
    return outcome;
}

} // namespace witchfinder
