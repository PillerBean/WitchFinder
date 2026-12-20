#pragma once

#include <atomic>
#include <functional>

#include "core/model/types.h"

namespace witchfinder {

using SearchProgressCallback = std::function<void(const SearchProgress&)>;

/// Synchronous search entry point. Enumerates structure regions in the
/// configured bounds and returns hits sorted by (Y, x, z).
///
/// Java low-Y search is native-only for all 7 groups and all ranges:
///   - javaSearchMode=0 (native fast): lossy native candidate discovery
///     (qy14 swamp sniff + footprint-centre baseheight), then exact predictor.
///   - javaSearchMode=1 (full exhaustive): every placement candidate, only
///     lossless SwampHutStructure precheck.
/// SearchHit::approxY is the exact native HPos.  Java biome maps and RTree
/// lookup tables still come from the vendored cubiomes port; Bedrock coverage
/// uses its own independent model/DLL.  No LowYSwampHut engine remains.
///
/// The optional cancel flag is polled between work units. The optional progress
/// callback is invoked serially (never concurrently with itself): roughly every
/// 100 ms on the cubiomes path, and at start / after each Z band / at the end
/// on the exact path.
SearchOutcome runSearch(const SearchConfig& config,
                        const std::atomic<bool>* cancelRequested = nullptr,
                        const SearchProgressCallback& onProgress = {});

}  // namespace witchfinder
