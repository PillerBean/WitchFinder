#include "core/search/java263_search.h"

#include <algorithm>
#include <chrono>
#include <string>
#include <utility>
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
    auto lastReport = Clock::now();
    try {
        result = java263::searchSwampHutExactVersion(
            static_cast<std::uint64_t>(config.seed), bounds.minX, bounds.maxX,
            bounds.minZ, bounds.maxZ, config.lowYThreshold, config.versionId,
            /*certifiedOnly=*/false, config.lowYMin,
            /*prefilterMode=*/config.javaSearchMode == 1 ? 1 : 2,
            cancelRequested,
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

SearchOutcome refineJava263LowyHits(const SearchConfig& config,
                                    SearchOutcome outcome) {
    if (config.platform != Platform::Java ||
        !java263::versionProfileSupported(config.versionId) ||
        outcome.error != SearchError::None || outcome.cancelled) {
        return outcome;
    }
    std::vector<SearchHit> kept;
    kept.reserve(outcome.hits.size());
    for (const SearchHit& h : outcome.hits) {
        // Swamp-hut origin x/z is the chunk min corner; a non-aligned hit
        // cannot come from the structure origin formula.
        if ((h.x & 15) != 0 || (h.z & 15) != 0) continue;
        const auto p = java263::predictSwampHutVersion(
            static_cast<std::uint64_t>(config.seed), h.x >> 4, h.z >> 4,
            config.versionId);
        if (!p.placement_candidate || !p.gate_ok || p.x0 != h.x || p.z0 != h.z ||
            p.hpos < config.lowYMin || p.hpos > config.lowYThreshold) {
            continue;
        }
        SearchHit nh{p.hpos, p.x0, p.z0};
        nh.earlyRiskFlags = p.earlyRiskFlags;
        nh.hposRisk = p.hposRisk();
        kept.push_back(nh);
    }
    std::sort(kept.begin(), kept.end(), [](const SearchHit& a, const SearchHit& b) {
        if (a.approxY != b.approxY) return a.approxY < b.approxY;
        if (a.x != b.x) return a.x < b.x;
        return a.z < b.z;
    });
    outcome.progress.hits = static_cast<int>(kept.size());
    if (config.maxResults > 0 &&
        kept.size() > static_cast<std::size_t>(config.maxResults))
        kept.resize(static_cast<std::size_t>(config.maxResults));
    outcome.hits = std::move(kept);
    return outcome;
}

} // namespace witchfinder
