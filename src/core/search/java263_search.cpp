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
}

namespace witchfinder {
namespace {

using Clock = std::chrono::steady_clock;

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
// aquifer/carver/noise state and its own java263_ctx (see wf_tls.h); work is
// split by contiguous gx rows.  Progress is reported serially from the calling
// thread; cancellation is polled every ~20 ms and by every worker per region.
java263::ExactSearchResult searchNativeParallel(
    std::uint64_t seed, std::int64_t minX, std::int64_t maxX,
    std::int64_t minZ, std::int64_t maxZ, int maxY, int versionId,
    bool certifiedOnly, int minY, int prefilterMode, int threadCount,
    const std::atomic<bool>* cancelRequested,
    const std::function<void(std::int64_t, std::int64_t)>& onProgress) {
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
            minY, prefilterMode, cancelRequested, onProgress);
    }

    std::unique_ptr<std::atomic<std::int64_t>[]> done(
        new std::atomic<std::int64_t>[workers]);
    for (int i = 0; i < workers; ++i) done[i].store(0, std::memory_order_relaxed);
    std::atomic<int> active{0};
    std::atomic<bool> stop{false};
    std::vector<java263::ExactSearchResult> parts(static_cast<std::size_t>(workers));
    std::vector<std::exception_ptr> errors(static_cast<std::size_t>(workers));
    std::vector<std::thread> threads;
    threads.reserve(static_cast<std::size_t>(workers));
    for (int w = 0; w < workers; ++w) {
        const std::int64_t rowBegin = minGx + (gxCount * w) / workers;
        const std::int64_t rowEnd = minGx + (gxCount * (w + 1)) / workers - 1;
        if (rowBegin > rowEnd) continue;
        const std::int64_t bandMinX = std::max(minX, rowBegin * 512LL);
        const std::int64_t bandMaxX = std::min(maxX, rowEnd * 512LL + 511LL);
        active.fetch_add(1, std::memory_order_acq_rel);
        try {
            threads.emplace_back([&, w, rowBegin, rowEnd, bandMinX, bandMaxX]() {
                try {
                    parts[static_cast<std::size_t>(w)] =
                        java263::searchSwampHutExactVersion(
                            seed, bandMinX, bandMaxX, minZ, maxZ, maxY,
                            versionId, certifiedOnly, minY, prefilterMode, &stop,
                            [&, w](std::int64_t d, std::int64_t) {
                                done[w].store(d, std::memory_order_relaxed);
                            });
                    const std::int64_t bandTotal =
                        (rowEnd - rowBegin + 1) * gzCount;
                    if (!parts[static_cast<std::size_t>(w)].cancelled)
                        done[w].store(bandTotal, std::memory_order_relaxed);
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
            minY, prefilterMode, cancelRequested, onProgress);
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

// GPU fast-tier screen + parallel CPU post-filter.  The GPU grid is split into
// horizontal bands; candidates from band i are post-filtered on CPU threads
// while the GPU screens band i+1.  GPU returns only entrance-survivor candidate
// chunk centres (lossy fast prefilter); CPU then applies PSL>=56, footprint-
// centre baseheight, exact start gate and HPos.  gpuOk is set false when
// OpenCL is unavailable / fails so the caller can fall back to the CPU path.
java263::ExactSearchResult searchNativeGpu(
    std::uint64_t seed, std::int64_t minX, std::int64_t maxX,
    std::int64_t minZ, std::int64_t maxZ, int maxY, int versionId,
    int minY, int threadCount, const std::atomic<bool>* cancelRequested,
    const std::function<void(std::int64_t, std::int64_t)>& onProgress,
    bool* gpuOk) {
    *gpuOk = false;
    java263::ExactSearchResult result;
    const int tree = java263::gateTreeForVersion(versionId);
    if (tree < 0) return result;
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

    int bands = totalGrid >= 8000000 ? 32 : 1;
    if (const char* bandEnv = std::getenv("WF_GPU_BANDS")) {
        const int v = std::atoi(bandEnv);
        if (v >= 1 && v <= 64) bands = v;
    }
    int postThreadCount = std::min(threadCount, 8);
    if (const char* postEnv = std::getenv("WF_GPU_POST_THREADS")) {
        const int v = std::atoi(postEnv);
        if (v >= 1 && v <= 64) postThreadCount = v;
    }
    constexpr int kPslMin = 56;
    // The entrance low-Y proxy is calibrated on deep low-Y huts (refs -43..-55).
    // For Y max <= 0 it is still the full GPU low-Y prefilter: a 137M-region
    // threshold -10 scan and 15M-region threshold 0 scan found only the deep
    // target (-54); no intermediate -40..0 hits.  For Y max > 0 (e.g. the 320
    // oracle with surface-height hits 63..80) GPU only prefilters swamp
    // candidates and CPU applies the generic final_get low-Y proxy.
    const bool useEntranceFilter = maxY <= 0;
    const auto started = Clock::now();
    double rawScreenSeconds = 0.0;
    std::int64_t rawSwamp = 0;
    std::int64_t rawEntrance = 0;
    std::int64_t pslPassTotal = 0;
    std::int64_t basePassTotal = 0;
    std::int64_t scannedBase = 0;
    bool cancelled = false;

    struct CpuBatch {
        std::vector<std::pair<int, int>> cands;
        std::vector<std::thread> threads;
        std::vector<std::vector<java263::HutPrediction>> hits;
        std::vector<std::exception_ptr> errors;
        std::atomic<std::int64_t> gatePasses{0};
        std::atomic<std::int64_t> pslPasses{0};
        std::atomic<std::int64_t> basePasses{0};
        std::atomic<bool> stop{false};
        std::atomic<std::size_t> nextIndex{0};
        void reset() {
            cands.clear();
            threads.clear();
            hits.clear();
            errors.clear();
            gatePasses.store(0, std::memory_order_relaxed);
            pslPasses.store(0, std::memory_order_relaxed);
            basePasses.store(0, std::memory_order_relaxed);
            stop.store(false, std::memory_order_relaxed);
            nextIndex.store(0, std::memory_order_relaxed);
        }
    };
    CpuBatch pending;
    bool hasPending = false;

    auto launchBatch = [&]() {
        if (pending.cands.empty()) return;
        const int workers = static_cast<int>(std::min<std::int64_t>(
            std::max(1, postThreadCount), static_cast<std::int64_t>(pending.cands.size())));
        pending.hits.resize(static_cast<std::size_t>(workers));
        pending.errors.resize(static_cast<std::size_t>(workers));
        pending.threads.reserve(static_cast<std::size_t>(workers));
        for (int w = 0; w < workers; ++w) {
            try {
                pending.threads.emplace_back([&, w]() {
                    try {
                        gate263_set_tree_version(tree);
                        struct CtxGuard {
                            java263_ctx* c;
                            ~CtxGuard() { if (c) java263_ctx_destroy(c); }
                        } guard{java263_ctx_create(seed)};
                        if (!guard.c) return;
                        auto& outHits = pending.hits[static_cast<std::size_t>(w)];
                        for (;;) {
                            if (pending.stop.load(std::memory_order_relaxed) ||
                                (cancelRequested &&
                                 cancelRequested->load(std::memory_order_relaxed))) {
                                pending.stop.store(true, std::memory_order_relaxed);
                                break;
                            }
                            const std::size_t idx =
                                pending.nextIndex.fetch_add(1, std::memory_order_relaxed);
                            if (idx >= pending.cands.size()) break;
                            const int cx = pending.cands[idx].first;
                            const int cz = pending.cands[idx].second;
                            if (useEntranceFilter) {
                                const int psl =
                                    java263::swampHutFootprintCenterPsl(seed, cx, cz);
                                if (psl < kPslMin) continue;
                                pending.pslPasses.fetch_add(1, std::memory_order_relaxed);
                                const int base =
                                    java263::swampHutFootprintCenterBaseY(seed, cx, cz);
                                if (base > maxY + 16) continue;
                                pending.basePasses.fetch_add(1, std::memory_order_relaxed);
                            } else {
                                // Generic fast low-Y proxy for Y max > -40: GPU only
                                // prefilters qy14 swamp candidates; CPU keeps the
                                // existing final_get(probeY) + baseheight behaviour.
                                const int probeY = std::clamp(maxY + 8, -64, 319);
                                if (!java263::swampHutFootprintCenterLowYQuick(
                                        seed, cx, cz, probeY))
                                    continue;
                                const int base =
                                    java263::swampHutFootprintCenterBaseY(seed, cx, cz);
                                if (base > maxY + 16) continue;
                                pending.basePasses.fetch_add(1, std::memory_order_relaxed);
                            }
                            auto p = java263::predictSwampHutWithContext(
                                seed, cx, cz, versionId, guard.c);
                            if (p.gate_ok) pending.gatePasses.fetch_add(1, std::memory_order_relaxed);
                            if (p.gate_ok && p.hpos >= minY && p.hpos <= maxY)
                                outHits.push_back(p);
                        }
                    } catch (...) {
                        pending.errors[static_cast<std::size_t>(w)] = std::current_exception();
                        pending.stop.store(true, std::memory_order_relaxed);
                    }
                });
            } catch (...) {
                pending.errors[static_cast<std::size_t>(w)] = std::current_exception();
                pending.stop.store(true, std::memory_order_relaxed);
            }
        }
        hasPending = true;
    };

    auto joinPending = [&]() {
        if (!hasPending) return;
        for (auto& t : pending.threads) t.join();
        pending.threads.clear();
        hasPending = false;
        for (auto& e : pending.errors)
            if (e) std::rethrow_exception(e);
        result.gatePasses += pending.gatePasses.load(std::memory_order_relaxed);
        pslPassTotal += pending.pslPasses.load(std::memory_order_relaxed);
        basePassTotal += pending.basePasses.load(std::memory_order_relaxed);
        for (auto& h : pending.hits)
            result.hits.insert(result.hits.end(), h.begin(), h.end());
        if (pending.stop.load(std::memory_order_relaxed) ||
            (cancelRequested && cancelRequested->load(std::memory_order_relaxed)))
            cancelled = true;
    };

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
            useEntranceFilter);
        if (!screen.ok) {
            joinPending();
            return result; // caller falls back to CPU
        }
        rawScreenSeconds += screen.screenSeconds;
        rawSwamp += screen.swampCount;
        rawEntrance += screen.entranceCount;
        scannedBase += screen.scannedGrid;
        result.processed = scannedBase;
        // Band i-1 CPU post ran while band i was on the GPU; wait for it now.
        joinPending();
        if (screen.cancelled) cancelled = true;
        if (cancelled) break;

        pending.reset();
        pending.cands.reserve(screen.candidates.size());
        for (const auto& c : screen.candidates) {
            const std::int64_t ox = static_cast<std::int64_t>(c.first) * 16;
            const std::int64_t oz = static_cast<std::int64_t>(c.second) * 16;
            if (c.first < minCx || c.first > maxCx || c.second < minCz || c.second > maxCz)
                continue;
            if (ox < minX || ox > maxX || oz < minZ || oz > maxZ) continue;
            pending.cands.push_back(c);
        }
        launchBatch();
    }
    joinPending();

    result.processed = cancelled ? std::min(scannedBase, totalGrid) : totalGrid;
    result.cancelled = cancelled;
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
                     "gpu-pipeline: total=%.2fs rawScreen=%.2fs scanned=%lld swamp=%lld "
                     "entrance=%lld hits=%zu gatePasses=%lld psl=%lld base=%lld cancelled=%d\n",
                     totalSec, rawScreenSeconds, static_cast<long long>(scannedBase),
                     static_cast<long long>(rawSwamp), static_cast<long long>(rawEntrance),
                     result.hits.size(), static_cast<long long>(result.gatePasses),
                     static_cast<long long>(pslPassTotal),
                     static_cast<long long>(basePassTotal),
                     cancelled ? 1 : 0);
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

    java263::ExactSearchResult result;
    const int threadCount = resolveJavaThreadCount(config.threads, total);
    const bool gpuEligible = config.gpuAccel && config.javaSearchMode != 1;
    bool ranGpu = false;
    auto lastReport = Clock::now();
    try {
        auto progressAdapter = [&](std::int64_t done, std::int64_t totalGrid) {
            outcome.progress.processedRegions = done;
            outcome.progress.totalRegions = totalGrid;
            const auto now = Clock::now();
            if (onProgress && (done == totalGrid ||
                               std::chrono::duration_cast<std::chrono::milliseconds>(
                                   now - lastReport).count() >= 100)) {
                lastReport = now;
                SearchProgress p = outcome.progress;
                p.hits = static_cast<int>(result.hits.size());
                onProgress(p);
            }
        };
        if (gpuEligible) {
            bool gpuOk = false;
            result = searchNativeGpu(
                static_cast<std::uint64_t>(config.seed), bounds.minX, bounds.maxX,
                bounds.minZ, bounds.maxZ, config.lowYThreshold, config.versionId,
                config.lowYMin, threadCount, cancelRequested, progressAdapter,
                &gpuOk);
            ranGpu = gpuOk;
        }
        if (!ranGpu) {
            result = searchNativeParallel(
                static_cast<std::uint64_t>(config.seed), bounds.minX, bounds.maxX,
                bounds.minZ, bounds.maxZ, config.lowYThreshold, config.versionId,
                /*certifiedOnly=*/false, config.lowYMin,
                /*prefilterMode=*/config.javaSearchMode == 1 ? 1 : 2,
                threadCount, cancelRequested, progressAdapter);
        }
    } catch (...) {
        outcome.error = SearchError::InternalError;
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
