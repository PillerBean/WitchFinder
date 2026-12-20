#include "core/search/java263_search.h"

#include <algorithm>
#include <chrono>
#include <string>
#include <vector>

#include "core/worldgen/java263/java263_predictor.h"

namespace witchfinder {
namespace {

using Clock = std::chrono::steady_clock;

} // namespace

SearchOutcome runJava263ExactSearch(const SearchConfig& config,
                                    const std::atomic<bool>* cancelRequested,
                                    const SearchProgressCallback& onProgress) {
    const auto started = Clock::now();
    SearchOutcome outcome;
    outcome.config = config;

    std::string reason;
    if (config.platform != Platform::Java || config.versionId != 0 ||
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
        return outcome;
    }

    const auto result = java263::searchSwampHutExact(
        static_cast<std::uint64_t>(config.seed), bounds.minX, bounds.maxX,
        bounds.minZ, bounds.maxZ, config.lowYThreshold, /*certifiedOnly=*/false);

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

    outcome.progress.processedRegions = total;
    outcome.progress.hits = static_cast<int>(outcome.hits.size());
    outcome.progress.completed = true;
    outcome.progress.cancelled = false;
    outcome.elapsedSeconds = std::chrono::duration<double>(Clock::now() - started).count();

    try {
        if (onProgress) onProgress(outcome.progress);
    } catch (...) {
        outcome.error = SearchError::InternalError;
    }
    return outcome;
}

} // namespace witchfinder
