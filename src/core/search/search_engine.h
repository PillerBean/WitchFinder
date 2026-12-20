#pragma once

#include <atomic>
#include <functional>

#include "core/model/types.h"

namespace witchfinder {

using SearchProgressCallback = std::function<void(const SearchProgress&)>;

/// Synchronous search entry point. Enumerates all structure regions in the
/// configured bounds, keeps candidate origins inside the effective search
/// square, and returns results sorted by (Y, x, z). Supported Java version
/// groups are served by the MIT LowYSwampHut exact tier
/// (core/search/lowyswamphut_engine.h); Java 26.3 additionally routes small
/// search squares (<=256 regions) through the native Java 26.3 exact port
/// (core/worldgen/java263/, see java263_search.h). SearchHit::approxY then
/// carries the exact footprint average height. All other groups -- including
/// 1.21.4, 1.21-1.21.3, 26.4 and every Bedrock group -- keep the cubiomes-
/// based approximation.
///
/// The optional cancel flag is polled between work units. The optional progress
/// callback is invoked serially (never concurrently with itself): roughly every
/// 100 ms on the cubiomes path, and at start / after each Z band / at the end
/// on the exact path.
SearchOutcome runSearch(const SearchConfig& config,
                        const std::atomic<bool>* cancelRequested = nullptr,
                        const SearchProgressCallback& onProgress = {});

}  // namespace witchfinder
