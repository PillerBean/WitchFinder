#include "core/search/java263_search.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <exception>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "core/worldgen/java263/java263_predictor.h"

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
    auto lastReport = Clock::now();
    try {
        result = searchNativeParallel(
            static_cast<std::uint64_t>(config.seed), bounds.minX, bounds.maxX,
            bounds.minZ, bounds.maxZ, config.lowYThreshold, config.versionId,
            /*certifiedOnly=*/false, config.lowYMin,
            /*prefilterMode=*/config.javaSearchMode == 1 ? 1 : 2,
            threadCount, cancelRequested,
            [&](std::int64_t done, std::int64_t totalGrid) {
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
            });
    } catch (...) {
        outcome.error = SearchError::InternalError;
        outcome.elapsedSeconds = std::chrono::duration<double>(Clock::now() - started).count();
        return outcome;
    }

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
