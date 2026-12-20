#include "core/search/search_engine.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <exception>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

#include "core/search/bedrock_coverage.h"
#include "core/search/bedrock_mechanics.h"
#include "core/search/java263_search.h"
#include "core/search/lowyswamphut_engine.h"
#include "core/worldgen/version_registry.h"
#include "core/worldgen/world_gen_adapter.h"

namespace witchfinder {
namespace {

constexpr int kProgressIntervalMs = 100;
constexpr int kRegionsPerTask = 1024;

int resolvedThreadCount(int threads, std::int64_t totalRegions) {
    unsigned hw = std::thread::hardware_concurrency();
    int count = static_cast<int>(hw > 0 ? hw : 1u);
    if (threads > 0) count = std::min(count, threads);
    count = static_cast<int>(
        std::max<std::int64_t>(1, std::min<std::int64_t>(count, std::max<std::int64_t>(1, totalRegions))));
    return count;
}

SearchProgress snapshotProgress(const SearchConfig& config,
                                const std::atomic<std::int64_t>& processed,
                                const std::atomic<int>& hits,
                                bool coveragePhase) {
    SearchProgress progress;
    progress.totalRegions = regionCount(config);
    progress.processedRegions = processed.load(std::memory_order_relaxed);
    progress.hits = hits.load(std::memory_order_relaxed);
    progress.completed = false;
    progress.cancelled = false;
    progress.coveragePhase = coveragePhase;
    return progress;
}

struct WorkPlan {
    int minX = 0;
    int maxX = 0;
    int minZ = 0;
    int maxZ = 0;
    int segmentsPerRow = 1;
    std::int64_t totalRegions = 0;
};

WorkPlan makeWorkPlan(const BlockBounds& bounds, int& regionMinX, int& regionMaxX,
                      int& regionMinZ, int& regionMaxZ) {
    WorkPlan p;
    computeRegionBounds(bounds, regionMinX, regionMaxX, regionMinZ, regionMaxZ);
    if (regionMinX > regionMaxX || regionMinZ > regionMaxZ) return p;
    p.minX = regionMinX;
    p.maxX = regionMaxX;
    p.minZ = regionMinZ;
    p.maxZ = regionMaxZ;
    const int cols = regionMaxX - regionMinX + 1;
    p.segmentsPerRow = std::max(1, (cols + kRegionsPerTask - 1) / kRegionsPerTask);
    p.totalRegions = static_cast<std::int64_t>(cols) * (regionMaxZ - regionMinZ + 1);
    return p;
}

}  // namespace

SearchOutcome runSearch(const SearchConfig& config,
                        const std::atomic<bool>* cancelRequested,
                        const SearchProgressCallback& onProgress) {
    const auto startTime = std::chrono::steady_clock::now();
    SearchOutcome outcome;
    outcome.config = config;

    std::string invalidReason;
    if (!validateSearchConfig(config, &invalidReason)) {
        outcome.error = SearchError::InvalidConfiguration;
        outcome.progress.totalRegions = 0;
        outcome.elapsedSeconds = 0.0;
        return outcome;
    }
    const VersionInfo* version = findVersion(config.versionId);
    if (!version || version->platform != config.platform) {
        outcome.error = SearchError::InvalidConfiguration;
        return outcome;
    }

    // Java exact precision tier (v0.3.1): supported Java version groups are
    // served by the vendored MIT LowYSwampHut 2.0.3 engine, which computes the
    // exact footprint average height + aquifer/carver/true-biome gates.  All
    // other groups (and Bedrock) keep the cubiomes-based path below.
    if (config.platform == Platform::Java && config.javaSearchMode == 1) {
        // 完全穷举档: every placement candidate is tested natively; the only
        // pruning is the lossless SwampHutStructure precheck.
        return runJava263ExactSearch(config, cancelRequested, onProgress);
    }
    if (config.platform == Platform::Java && lowyExactSupported(config.versionId)) {
        // Native exact tier for all LowY-supported groups (26.3 / 26.2 /
        // 1.21.6-26.1.2 / 1.21.5).  Small squares enumerate every candidate
        // natively (version-specific RTree + shared terrain + early profile).
        // Larger ranges keep the old LowY phase-1 candidate discovery, then
        // every reported hit is re-evaluated by the native versioned predictor.
        if (regionCount(config) <= 256)
            return runJava263ExactSearch(config, cancelRequested, onProgress);
        SearchOutcome legacy = runLowyExactSearch(config, cancelRequested, onProgress);
        return refineJava263LowyHits(config, std::move(legacy));
    }

    // 1.21.4 / 1.21-1.21.3 / 26.4 (ids 4/5/6): small squares enumerate natively; larger
    // squares use the cubiomes candidate discovery and then the same versioned
    // native refinement (exact gate/HPos/risk; approx false positives dropped).
    if (config.platform == Platform::Java &&
        config.versionId >= 4 && config.versionId <= 6 &&
        regionCount(config) <= 256) {
        return runJava263ExactSearch(config, cancelRequested, onProgress);
    }

    const BlockBounds bounds = effectiveSearchBounds(config);
    int regionMinX = 0, regionMaxX = 0, regionMinZ = 0, regionMaxZ = 0;
    const WorkPlan plan = makeWorkPlan(bounds, regionMinX, regionMaxX, regionMinZ, regionMaxZ);
    const std::int64_t totalRegions = plan.totalRegions;
    const int threadCount = resolvedThreadCount(config.threads, totalRegions);
    const int rowCount = plan.maxZ - plan.minZ + 1;

    std::atomic<int> nextTask{0};
    std::atomic<std::int64_t> processed{0};
    std::atomic<int> hitCount{0};
    std::atomic<int> activeWorkers{0};
    std::atomic<bool> cancelSeen{false};
    std::atomic<bool> workerFailed{false};
    std::atomic<bool> abortRequested{false};
    std::mutex doneMutex;
    std::condition_variable doneCv;

    std::vector<std::vector<SearchHit>> javaParts(static_cast<std::size_t>(threadCount));
    std::vector<std::vector<BedrockHut>> bedrockParts(static_cast<std::size_t>(threadCount));

    auto isCancelled = [&]() {
        return abortRequested.load(std::memory_order_relaxed) ||
               (cancelRequested != nullptr && cancelRequested->load(std::memory_order_relaxed));
    };

    auto reportProgress = [&](const SearchProgress& p) {
        if (!onProgress) return;
        try {
            onProgress(p);
        } catch (...) {
            workerFailed.store(true, std::memory_order_relaxed);
            abortRequested.store(true, std::memory_order_relaxed);
        }
    };

    const std::int64_t totalTasks = static_cast<std::int64_t>(rowCount) * plan.segmentsPerRow;
    const bool bedrock = config.platform == Platform::Bedrock;

    auto worker = [&](int workerIndex) {
        try {
            auto adapter = makeWorldGen(WorldGenSettings{config.seed, config.platform,
                                                         config.versionId,
                                                         config.bedrockSimDistance});
            if (!adapter) {
                workerFailed.store(true, std::memory_order_relaxed);
                abortRequested.store(true, std::memory_order_relaxed);
                cancelSeen.store(true, std::memory_order_relaxed);
            } else {
                for (;;) {
                    if (isCancelled()) {
                        cancelSeen.store(true, std::memory_order_relaxed);
                        break;
                    }
                    const std::int64_t task = nextTask.fetch_add(1, std::memory_order_relaxed);
                    if (task >= totalTasks) break;
                    const int rz = plan.minZ + static_cast<int>(task / plan.segmentsPerRow);
                    const int seg = static_cast<int>(task % plan.segmentsPerRow);
                    const int xBegin = plan.minX + seg * kRegionsPerTask;
                    const int xEnd = std::min(plan.maxX, xBegin + kRegionsPerTask - 1);

                    for (int rx = xBegin; rx <= xEnd; ++rx) {
                        if (isCancelled()) {
                            cancelSeen.store(true, std::memory_order_relaxed);
                            break;
                        }
                        const StructurePosition pos = adapter->structurePosition(rx, rz);
                        // Candidate origins outside the clipped search square are
                        // never queried for biome / terrain.
                        if (pos.x < bounds.minX || pos.x > bounds.maxX ||
                            pos.z < bounds.minZ || pos.z > bounds.maxZ) {
                            processed.fetch_add(1, std::memory_order_relaxed);
                            continue;
                        }
                        if (!adapter->isViableSwampHut(pos.x, pos.z)) {
                            processed.fetch_add(1, std::memory_order_relaxed);
                            continue;
                        }
                        if (bedrock) {
                            bedrockParts[static_cast<std::size_t>(workerIndex)].push_back(
                                BedrockHut{pos.x, pos.z});
                            hitCount.fetch_add(1, std::memory_order_relaxed);
                        } else {
                            const int approxY =
                                adapter->estimateFrameY(pos.x, pos.z, config.lowYThreshold);
                            if (approxY <= config.lowYThreshold) {
                                javaParts[static_cast<std::size_t>(workerIndex)].push_back(
                                    SearchHit{approxY, pos.x, pos.z});
                                hitCount.fetch_add(1, std::memory_order_relaxed);
                            }
                        }
                        processed.fetch_add(1, std::memory_order_relaxed);
                    }
                    if (cancelSeen.load(std::memory_order_relaxed)) break;
                }
            }
        } catch (...) {
            workerFailed.store(true, std::memory_order_relaxed);
            cancelSeen.store(true, std::memory_order_relaxed);
            abortRequested.store(true, std::memory_order_relaxed);
        }
        if (activeWorkers.fetch_sub(1, std::memory_order_acq_rel) == 1) {
            std::lock_guard<std::mutex> lock(doneMutex);
            doneCv.notify_all();
        }
    };

    std::vector<std::thread> threads;
    threads.reserve(static_cast<std::size_t>(threadCount));
    for (int i = 0; i < threadCount; ++i) {
        activeWorkers.fetch_add(1, std::memory_order_acq_rel);
        try {
            threads.emplace_back(worker, i);
        } catch (...) {
            activeWorkers.fetch_sub(1, std::memory_order_acq_rel);
            workerFailed.store(true, std::memory_order_relaxed);
            abortRequested.store(true, std::memory_order_relaxed);
            cancelSeen.store(true, std::memory_order_relaxed);
            if (activeWorkers.load(std::memory_order_acquire) == 0) {
                std::lock_guard<std::mutex> lock(doneMutex);
                doneCv.notify_all();
            }
            break;
        }
    }

    {
        std::unique_lock<std::mutex> lock(doneMutex);
        while (activeWorkers.load(std::memory_order_acquire) > 0) {
            const bool finished = doneCv.wait_for(
                lock, std::chrono::milliseconds(kProgressIntervalMs),
                [&]() { return activeWorkers.load(std::memory_order_acquire) == 0; });
            if (finished) break;
            lock.unlock();
            reportProgress(snapshotProgress(config, processed, hitCount, false));
            lock.lock();
        }
    }
    for (auto& t : threads) {
        if (t.joinable()) t.join();
    }

    const bool failed = workerFailed.load(std::memory_order_relaxed);
    const bool cancelledDuringScan = cancelSeen.load(std::memory_order_relaxed);
    const std::int64_t finalProcessed = processed.load(std::memory_order_relaxed);

    if (bedrock) {
        if (!failed && !cancelledDuringScan) {
            for (auto& part : bedrockParts) {
                outcome.coverage.totalHuts += static_cast<int>(part.size());
            }
            std::vector<BedrockHut> huts;
            huts.reserve(static_cast<std::size_t>(outcome.coverage.totalHuts));
            for (auto& part : bedrockParts) {
                huts.insert(huts.end(), part.begin(), part.end());
            }
            // Deterministic order independent of thread completion.
            std::sort(huts.begin(), huts.end(), [](const BedrockHut& a, const BedrockHut& b) {
                if (a.x != b.x) return a.x < b.x;
                return a.z < b.z;
            });

            SearchProgress phase = snapshotProgress(config, processed, hitCount, true);
            phase.completed = false;
            reportProgress(phase);

            // Whole pre-1.20.50 groups: 1.16-1.17.41 (index 7), 1.18 (8), 1.19 (9).
            // The mixed 1.20-1.21.44 group (index 10) stays modern; see
            // bedrock_mechanics.h and docs/research.
            const bool pre12050Limit =
                version->bedrockIndex >= 7 && version->bedrockIndex <= 9;
            const BedrockSpawnModel model =
                bedrockSpawnModel(version->legacySpawn, config.bedrockSimDistance,
                                  pre12050Limit);
            BedrockCoverage result =
                findBestBedrockCoverage(huts, bounds, model, cancelRequested);
            if (cancelRequested && cancelRequested->load(std::memory_order_relaxed)) {
                cancelSeen.store(true, std::memory_order_relaxed);
            } else if (!failed) {
                result.totalHuts = static_cast<int>(huts.size());
                std::sort(result.huts.begin(), result.huts.end(),
                          [](const BedrockHut& a, const BedrockHut& b) {
                              if (a.x != b.x) return a.x < b.x;
                              return a.z < b.z;
                          });
                outcome.coverage = std::move(result);
            }
        }
    } else {
        for (auto& part : javaParts) {
            outcome.hits.insert(outcome.hits.end(), part.begin(), part.end());
        }
        std::sort(outcome.hits.begin(), outcome.hits.end(),
                  [](const SearchHit& a, const SearchHit& b) {
                      if (a.approxY != b.approxY) return a.approxY < b.approxY;
                      if (a.x != b.x) return a.x < b.x;
                      return a.z < b.z;
                  });
    }

    const bool cancelled = cancelSeen.load(std::memory_order_relaxed);
    outcome.error = failed ? SearchError::InternalError : SearchError::None;
    outcome.cancelled = cancelled && !failed;
    outcome.progress.totalRegions = totalRegions;
    outcome.progress.processedRegions = finalProcessed;
    outcome.progress.hits = static_cast<int>(outcome.hits.size());
    if (bedrock) {
        outcome.progress.hits = hitCount.load(std::memory_order_relaxed);
        outcome.progress.coveragePhase = !outcome.cancelled && !failed;
    }
    outcome.progress.completed = !failed && !outcome.cancelled && finalProcessed >= totalRegions;
    outcome.progress.cancelled = outcome.cancelled;
    outcome.elapsedSeconds =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - startTime).count();

    if (!bedrock && !failed && !cancelled && config.platform == Platform::Java &&
        config.versionId >= 4 && config.versionId <= 6) {
        outcome = refineJava263LowyHits(config, std::move(outcome));
    }

    reportProgress(outcome.progress);
    return outcome;
}

}  // namespace witchfinder
