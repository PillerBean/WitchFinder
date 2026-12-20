#pragma once

#include <atomic>

#include "core/model/types.h"
#include "core/search/search_engine.h"

namespace witchfinder {

/// Bounded exact native Java search (versioned RTree + shared terrain + exact
/// start gate + exact HPos + versioned early-structure flags).  It enumerates every swamp-hut
/// placement candidate in the effective search square, so it is exact without
/// any phase-1 climate approximation, but costs ~10-15 ms per candidate plus
/// ~0.1 s per gate survivor.  runSearch() dispatches to this path for version
/// 0..3 (26.3 / 26.2 / 1.21.6-26.1.2 / 1.21.5) when the effective region count
/// is small (<= 256); larger ranges keep old LowY phase-1 candidate discovery
/// and are refined natively (see refineJava263LowyHits).
SearchOutcome runJava263ExactSearch(const SearchConfig& config,
                                    const std::atomic<bool>* cancelRequested = nullptr,
                                    const SearchProgressCallback& onProgress = {});

/// Hybrid refinement for candidate lists on all 7 Java groups (ids 0..3 from
/// old LowYSwampHut phase-1; ids 4..6 from the cubiomes candidate scan):
/// replace every reported hit's approximate Y with the native versioned
/// exact HPos, attach
/// earlyRiskFlags/hposRisk, and drop hits that fail the exact placement/gate/
/// threshold checks (old-tier false positives).  Candidate discovery remains
/// the old phase-1 enumeration, so this does not recover old-tier false
/// negatives and is not a substitute for runJava263ExactSearch.
SearchOutcome refineJava263LowyHits(const SearchConfig& config,
                                    SearchOutcome outcome);

} // namespace witchfinder
