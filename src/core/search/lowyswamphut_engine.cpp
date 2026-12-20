// Java exact precision tier: drives the vendored MIT LowYSwampHutFinderBase
// 2.0.3 C core (third_party/lowyswamphut) through its scan-session API.
//
// This is the C++ counterpart of the archive's SearchController::start loop:
// one scan session per search (the expensive noise initialisation happens
// once), Z split into <= 64 bands for responsive cancellation, and a dynamic
// flat-hit buffer (12 ints per hit) that is retried/grown when a band reports
// more accepted hits than slots.  The C core computes exact footprint average
// height + aquifer/full-water check + carver + true swamp biome gate for the
// 63 footprint columns; we only filter origins to the effective search bounds,
// sort and convert to SearchOutcome.

#include "core/search/lowyswamphut_engine.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "core/worldgen/version_registry.h"

extern "C" {
#include "eval.h"
#include "search.h"
}

namespace witchfinder {
namespace {

using Clock = std::chrono::steady_clock;

// 64 instead of 256: each band starts/joins its worker threads.  10M-radius
// benchmark: 27.23s (256) -> 26.04s (64); full-map: 234.87s -> 234.74s
// (same order; full map is dominated by phase-1 noise, not band overhead).
// Kept at 64 for lower band-overhead / comparable cancellation latency.
constexpr int kMaxScanBands = 64;
constexpr int kInitialHitSlots = 64;
constexpr int kMaxHitSlots = 1000000;
constexpr int kIntsPerHit = LYSH_HUT_GRADE_INTS;  // 12

double secondsSince(Clock::time_point start) {
    return std::chrono::duration<double>(Clock::now() - start).count();
}

// Archive resolveThreads(): request <= 0 => all logical CPUs; otherwise clamp
// to [1, hardware].  The C session maps at most this many workers onto a band.
int resolveThreads(int requested) {
    const unsigned hw = std::thread::hardware_concurrency();
    const int hardware = hw > 0 ? static_cast<int>(hw) : 1;
    if (requested <= 0) return hardware;
    return std::max(1, std::min(requested, hardware));
}

// Archive phase1HeightFor(): the upstream product passes Math.max(maxY, -50)
// as the phase-1 maxHeight (its cave ladder clamps the floor to [-50, -40]).
// Our SearchConfig permits thresholds above -40 (e.g. 320 in tests); those are
// passed through unchanged, exactly like the archive wrapper.
int phase1HeightFor(int maxY) {
    return std::max(maxY, -50);
}

// Version mapping and caveats are documented in lowyswamphut_engine.h and
// third_party/lowyswamphut/VENDORED.md:
//   id 0/1 (26.3/26.2)            -> V26_2_26_3,   btree262; 26.3 reuses the
//                                     26.2-26.3 tree, so it is an approximation.
//   id 2/3 (1.21.6-26.1.2/1.21.5) -> V1_19_TO_26_1, btree215.
//   id 4/5/6 and Bedrock          -> unsupported here (cubiomes approximation).
bool fillPhase1Opts(int versionId, lysh_phase1_opts* opts) {
    std::memset(opts, 0, sizeof(*opts));
    switch (versionId) {
        case 0:  // 26.3
        case 1:  // 26.2
            opts->pre_26_2 = 0;
            opts->mc_1_18_2 = 0;
            return true;
        case 2:  // 1.21.6-26.1.2
        case 3:  // 1.21.5
            opts->pre_26_2 = 1;
            opts->mc_1_18_2 = 0;
            return true;
        default:
            return false;
    }
}

struct SessionDeleter {
    void operator()(lysh_scan_session* session) const noexcept {
        if (session) lysh_scan_session_free(session);
    }
};
using SessionPtr = std::unique_ptr<lysh_scan_session, SessionDeleter>;

bool hitLess(const SearchHit& a, const SearchHit& b) {
    if (a.approxY != b.approxY) return a.approxY < b.approxY;
    if (a.x != b.x) return a.x < b.x;
    return a.z < b.z;
}

}  // namespace

bool lowyExactSupported(int versionId) {
    switch (versionId) {
        case 0:  // 26.3 (26.2-26.3 btree262 branch; see caveat above)
        case 1:  // 26.2
        case 2:  // 1.21.6-26.1.2
        case 3:  // 1.21.5
            return true;
        default:
            return false;
    }
}

SearchOutcome runLowyExactSearch(const SearchConfig& config,
                                 const std::atomic<bool>* cancelRequested,
                                 const SearchProgressCallback& onProgress) {
    const auto startTime = Clock::now();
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
    if (!version || version->platform != config.platform ||
        !lowyExactSupported(config.versionId)) {
        outcome.error = SearchError::InvalidConfiguration;
        return outcome;
    }

    const BlockBounds bounds = effectiveSearchBounds(config);
    int regionMinX = 0, regionMaxX = 0, regionMinZ = 0, regionMaxZ = 0;
    computeRegionBounds(bounds, regionMinX, regionMaxX, regionMinZ, regionMaxZ);
    const std::int64_t totalRegions = regionCount(config);

    SearchProgress progress;
    progress.totalRegions = totalRegions;
    progress.processedRegions = 0;
    progress.hits = 0;
    progress.completed = false;
    progress.cancelled = false;
    progress.coveragePhase = false;

    bool failed = false;
    bool cancelled = false;

    // Progress callbacks are emitted from this thread only, one at a time.
    // A throw is an internal failure, mirroring the cubiomes runSearch path.
    auto emitProgress = [&](const SearchProgress& p) -> bool {
        if (!onProgress) return true;
        try {
            onProgress(p);
            return true;
        } catch (...) {
            failed = true;
            return false;
        }
    };

    // Initial snapshot (processed=0), like the first progress report of the
    // cubiomes path.
    emitProgress(progress);

    auto cancelFlagSet = [&]() {
        return cancelRequested != nullptr &&
               cancelRequested->load(std::memory_order_relaxed);
    };

    std::vector<SearchHit> hits;
    std::int64_t scanned = 0;

    if (!failed && !(cancelRequested != nullptr &&
                     cancelRequested->load(std::memory_order_relaxed))) {
        const int threads = resolveThreads(config.threads);
        const int phase1Height = phase1HeightFor(config.lowYThreshold);
        lysh_phase1_opts opts;
        if (!fillPhase1Opts(config.versionId, &opts)) {
            failed = true;  // defensive: lowyExactSupported() already checked
        }

        SessionPtr session;
        if (!failed) {
            session.reset(lysh_scan_session_open(
                static_cast<std::uint64_t>(config.seed), &opts, phase1Height, 0, threads));
            if (!session) {
                // Allocation failure or invalid session arguments.
                failed = true;
            }
        }

        double profile_ms_sum = 0.0, profile_p2_ms_sum = 0.0;
        long long profile_evaluated = 0;
        if (session) {
            const int totalZ = regionMaxZ - regionMinZ + 1;
            const int bands = std::max(1, std::min(kMaxScanBands, totalZ));
            const int bandZ = std::max(1, (totalZ + bands - 1) / bands);
            std::vector<int> buffer(static_cast<std::size_t>(kInitialHitSlots) *
                                    kIntsPerHit);
            try {
                for (int z = regionMinZ; z <= regionMaxZ; z += bandZ) {
                    if (cancelFlagSet()) {
                        cancelled = true;
                        break;
                    }
                    const int zEnd = std::min(regionMaxZ + 1, z + bandZ);

                    lysh_hut_grade grade;
                    int cap = static_cast<int>(buffer.size() / kIntsPerHit);
                    for (;;) {
                        std::memset(&grade, 0, sizeof(grade));
                        grade.hits = buffer.data();
                        grade.hits_cap = cap;
                        lysh_scan_session_band(session.get(), regionMinX, regionMaxX + 1,
                                               z, zEnd, config.lowYThreshold, &grade);
                        if (grade.accepted <= grade.hits_written) break;
                        if (grade.accepted > cap && cap < kMaxHitSlots) {
                            cap = static_cast<int>(std::min<std::int64_t>(
                                kMaxHitSlots,
                                std::max<std::int64_t>(grade.accepted,
                                                       static_cast<std::int64_t>(cap) * 2)));
                            buffer.resize(static_cast<std::size_t>(cap) * kIntsPerHit);
                            continue;
                        }
                        // The C core records at most 1024 accepted decisions per
                        // worker per band.  A pathological band could therefore
                        // still be truncated; like the archive wrapper we keep
                        // the reported hits rather than failing the whole search.
                        break;
                    }

                    for (int i = 0; i < grade.hits_written; ++i) {
                        const int* g = buffer.data() +
                                       static_cast<std::size_t>(i) * kIntsPerHit;
                        // Flat layout: [hutX, hutZ, rx, rz, dir, avg_y, flooded,
                        // ok, wet_columns, size_x, size_z, reject].
                        if (g[7] == 0) continue;  // only real accepted results
                        const int hutX = g[0];
                        const int hutZ = g[1];
                        // Same origin filter as the cubiomes loop: candidates
                        // outside the effective (clipped) block square are not
                        // hits.  No biome/terrain re-check is done here.
                        if (hutX < bounds.minX || hutX > bounds.maxX ||
                            hutZ < bounds.minZ || hutZ > bounds.maxZ) {
                            continue;
                        }
                        hits.push_back(SearchHit{g[5], hutX, hutZ});
                    }

                    scanned += grade.scanned;
                    profile_ms_sum += grade.ms;
                    profile_p2_ms_sum += grade.p2_ms;
                    profile_evaluated += grade.evaluated;
                    progress.processedRegions =
                        std::min<std::int64_t>(scanned, totalRegions);
                    progress.hits = static_cast<int>(hits.size());
                    if (!emitProgress(progress)) break;  // callback threw
                    if (cancelFlagSet()) {
                        // Cancel arrived while the band was running: keep this
                        // band's hits/scanned, skip the remaining bands.
                        cancelled = true;
                        break;
                    }
                }
            } catch (...) {
                // std::bad_alloc from buffer growth, or an unexpected C++ throw.
                failed = true;
            }
        }
        if (std::getenv("WITCHFINDER_LOWY_PROFILE") != nullptr) {
            std::fprintf(stderr,
                         "[lowy profile] elapsed=%.3fs phase2_cpu=%.3fs evaluated=%lld\n",
                         secondsSince(startTime), profile_p2_ms_sum / 1000.0,
                         profile_evaluated);
        }
    } else if (!failed && cancelRequested != nullptr) {
        // Pre-set cancel flag: do not open the session or scan anything.
        cancelled = true;
    }

    std::sort(hits.begin(), hits.end(), hitLess);
    outcome.hits = std::move(hits);

    const std::int64_t processed = std::min<std::int64_t>(scanned, totalRegions);
    outcome.error = failed ? SearchError::InternalError : SearchError::None;
    outcome.cancelled = cancelled && !failed;
    outcome.progress.totalRegions = totalRegions;
    outcome.progress.processedRegions = processed;
    outcome.progress.hits = static_cast<int>(outcome.hits.size());
    // Cancel takes precedence: completed is only claimed when the whole scan
    // ran through and was not cancelled.
    outcome.progress.completed = !failed && !cancelled && processed >= totalRegions;
    outcome.progress.cancelled = outcome.cancelled;
    outcome.progress.coveragePhase = false;
    outcome.elapsedSeconds = secondsSince(startTime);

    // Final snapshot, always emitted (also for cancelled/failed outcomes).
    if (onProgress) {
        try {
            onProgress(outcome.progress);
        } catch (...) {
            if (!failed) {
                failed = true;
                outcome.error = SearchError::InternalError;
                outcome.cancelled = false;
                outcome.progress.cancelled = false;
                outcome.progress.completed = false;
            }
        }
    }
    return outcome;
}

}  // namespace witchfinder
