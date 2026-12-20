#pragma once

#include <atomic>

#include "core/model/types.h"
#include "core/search/search_engine.h"

namespace witchfinder {

/// Native Java low-Y search for every Java version group and range.
///
/// - javaSearchMode=0 (原生精准档): native fast/lossy candidate discovery
///   (qy14 swamp sniff + footprint-centre baseheight) followed by the exact
///   predictor; candidate discovery is documented as non-exhaustive.
/// - javaSearchMode=1 (完全穷举档): enumerate every placement candidate and
///   apply only the lossless SwampHutStructure precheck.
///
/// Both modes then use the native versioned RTree / shared terrain / exact
/// start gate / exact HPos / early-structure flags.  Semantics: Y range is
/// inclusive [lowYMin, lowYThreshold], results sorted by (Y, x, z), and
/// maxResults (0 = unlimited) truncates only the sorted list; progress.hits
/// keeps the total before truncation.
SearchOutcome runJava263ExactSearch(const SearchConfig& config,
                                    const std::atomic<bool>* cancelRequested = nullptr,
                                    const SearchProgressCallback& onProgress = {});

} // namespace witchfinder
