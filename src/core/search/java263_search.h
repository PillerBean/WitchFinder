#pragma once

#include <atomic>

#include "core/model/types.h"
#include "core/search/search_engine.h"

namespace witchfinder {

/// Bounded exact Java 26.3 search (native terrain + exact start gate + exact
/// HPos + native early-structure risk flags).  It enumerates every swamp-hut
/// placement candidate in the effective search square, so it is exact without
/// any phase-1 climate approximation, but costs ~10-15 ms per candidate plus
/// ~0.1 s per gate survivor.  runSearch() dispatches to this path for version
/// 0 (26.3) only when the effective region count is small (<= 256); larger
/// ranges keep the old LowYSwampHut 2.0.3 exact tier for now.
SearchOutcome runJava263ExactSearch(const SearchConfig& config,
                                    const std::atomic<bool>* cancelRequested = nullptr,
                                    const SearchProgressCallback& onProgress = {});

/// Hybrid refinement for the old LowYSwampHut candidate list on 26.3: replace
/// every reported hit's old-tier approxY with the native exact HPos, attach
/// earlyRiskFlags/hposRisk, and drop hits that fail the exact placement/gate/
/// threshold checks (old-tier false positives).  Candidate discovery remains
/// the old phase-1 enumeration, so this does not recover old-tier false
/// negatives and is not a substitute for runJava263ExactSearch.
SearchOutcome refineJava263LowyHits(const SearchConfig& config,
                                    SearchOutcome outcome);

} // namespace witchfinder
