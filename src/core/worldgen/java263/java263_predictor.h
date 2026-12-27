#ifndef JAVA263_PREDICTOR_H
#define JAVA263_PREDICTOR_H

#include <cstdint>
#include <atomic>
#include <functional>
#include <utility>
#include <vector>

#include "../../model/types.h"

struct java263_ctx;

namespace witchfinder {
namespace java263 {

/* Early-structure / Beardifier risk flags (conservative placement-level gate).
 * A flagged candidate's exact terrain HPos may be shifted by early block
 * writes (trial_chambers, mineshaft, abandoned_camp_swamp,
 * ruined_portal_swamp) or by a Beardifier 24-block kernel.  The flags are
 * deliberately over-approximate: camp/ruined_portal use the proven 2x2 NW
 * chunk reach, trial_chambers uses the 4-sample chunk envelope, mineshaft
 * uses exact piece geometry (mineshaft263 + moveBelowSeaLevel replay), and
 * village/outpost/trail/ancient-city use coarse placement radii (Beardifier
 * geometry is not modelled).  Strongholds are not gated. */
enum : std::uint32_t {
    kRiskCamp = 1u << 0,
    kRiskTrialChambers = 1u << 1,
    kRiskRuinedPortal = 1u << 2,
    kRiskMineshaftChunk = 1u << 3,     /* some exact piece bbox touches hut chunk */
    kRiskMineshaftFootprint = 1u << 4, /* exact piece bbox intersects hut footprint */
    kRiskMineshaftAboveHp = 1u << 5,   /* footprint piece maxY >= terrain HPos */
    kRiskOtherBeardCoarse = 1u << 6,   /* nearby village/outpost/trail/ancient-city
                                          placement (coarse radius; beard_thin/bury/
                                          beard_box geometry NOT modelled) */
    kRiskMineshaftReachesTop = 1u << 7, /* some footprint mineshaft piece has
                                           maxY >= a baseline footprint column top
                                           (sound per-column reach test) */
    /* Reserved for a version whose early-structure profile is not validated.
     * All 7 Java groups have now passed full-world early-risk Oracle samples
     * (26.3 originally, 26.2/1.21.3/1.21.4/1.21.5/26.1.2/26.4 in the
     * v0.4.x follow-up), so no prediction currently sets this bit. */
    kRiskEarlyUnvalidated = 1u << 8,
};

/* One swamp-hut start candidate (a chunk that may hold the structure start).
 *
 * Exactness scope: placement candidate, start gate, orientation, 63-column
 * terrain HPos, piece bounding box and spawn box.  The heightmap is the exact
 * 26.3 generation-time terrain (see height263.h).  Early structures and the
 * Beardifier are NOT applied; those can shift HPos on flagged candidates and
 * must be checked with the java263 early-structure risk gate. */
struct HutPrediction {
    int chunk_x = 0;
    int chunk_z = 0;
    bool placement_candidate = false;
    bool gate_ok = false;
    int start_y = 0;
    int orientation_index = 0; /* 0=NORTH,1=EAST,2=SOUTH,3=WEST */
    bool wide_x = false;       /* true: 9(x) x 7(z); false: 7(x) x 9(z) */
    int x0 = 0, z0 = 0, x1 = 0, z1 = 0; /* inclusive piece x/z bounds */
    int hpos = 0;              /* HPos = truncating mean of 63 column heights */
    int bb_min_y = 0;          /* hpos */
    int bb_max_y = 0;          /* hpos + 6 */
    /* Spawn box for the swamp_hut monster(swamp hut)->witch and
     * creature(swamp_hut)->cat entries is structural: structureHasPieceAt
     * only requires a piece whose bounding box contains the position, so the
     * effective spawn box is the piece bbox itself (closed interval). */
    int spawn_x0 = 0, spawn_y0 = 0, spawn_z0 = 0;
    int spawn_x1 = 0, spawn_y1 = 0, spawn_z1 = 0;
    /* Conservative early-structure / Beardifier risk; 0 for the certified
     * terrain-only HPos.  Bit values kRisk* above.  Only evaluated for
     * placement candidates whose gate passes. */
    std::uint32_t earlyRiskFlags = 0;
    bool earlyRisk() const { return earlyRiskFlags != 0; }
    /* Risks that can actually change the 63-column HPos: camps/trial/ruined
     * envelope, or a mineshaft piece that actually reaches a footprint
     * column top (kRiskMineshaftReachesTop).  Mineshaft pieces that only
     * touch the chunk or stay below every footprint top do not count. */
    bool hposRisk() const {
        return (earlyRiskFlags & (kRiskCamp | kRiskTrialChambers | kRiskRuinedPortal |
                                  kRiskMineshaftReachesTop | kRiskOtherBeardCoarse |
                                  kRiskEarlyUnvalidated)) != 0;
    }
};

/* True iff (cx,cz) is the RandomSpreadStructurePlacement candidate for the
 * swamp_hut set (spacing 32, separation 8, salt 14357620, frequency 1.0). */
bool isSwampHutPlacementCandidate(std::uint64_t seed, int cx, int cz);

/* Fast/lossy native prefilter helper: baseheight at the actual footprint
 * centre (orientation/BB from largeFeatureSeed).  Caller must have the
 * version tree selected and gate263_init(seed) done (e.g. after ctx_create). */
int swampHutFootprintCenterBaseY(std::uint64_t seed, int cx, int cz);
/* Footprint-centre PSL (fast-tier low-Y proxy, validated against public refs). */
int swampHutFootprintCenterPsl(std::uint64_t seed, int cx, int cz);

/* Placement candidate chunk for a 32x32 region grid cell (gx, gz), exposed
 * for the GPU prefilter so it does not duplicate the RandomSpread logic. */
std::pair<int, int> swampHutPlacementCandidateChunk(std::uint64_t seed,
                                                    std::int64_t gx,
                                                    std::int64_t gz);

/* RTree profile selected by a Java version registry id (-1 if unsupported). */
int gateTreeForVersion(int versionId);

/* Fast exact-prediction helper for GPU-selected candidates: caller must have
 * selected the version tree, the gate263 world type (gate263_set_world_type;
 * 3 = Amplified) and created `ctx` on the current thread.  The gate, terrain
 * HPos and early-risk computation then follow that world type. */
HutPrediction predictSwampHutWithContext(std::uint64_t seed, int cx, int cz,
                                         int versionId, java263_ctx* ctx);

/* Fast/lossy low-Y proxy (fast tier only): sample the final terrain density
 * at the footprint centre at probeY and return true when that sample is
 * air/water (<= 0).  The generic fast path (maxY > 0) passes
 * probeY = clamp(maxY + 8, -64, 319); the maxY <= 0 fast tier uses the
 * entrance/PSL proxy instead of this probe.  Callee must have the version
 * tree selected and gate263_init(seed) done. */
int swampHutFootprintCenterLowYQuick(std::uint64_t seed, int cx, int cz, int probeY);

/* Evaluate the conservative early-structure risk flags for any chunk (not
 * only placement candidates), using the RNG-predicted hut orientation for
 * the footprint.  If haveHp is true, hp is the terrain HPos used for the
 * mineshaft "piece maxY >= hp" flag. */
std::uint32_t evaluateEarlyRisk(std::uint64_t seed, int cx, int cz,
                                int hp, bool haveHp);

/* Version-aware early risk: camp only 26.3/26.4; mineshaft uses the version's
 * MC_* branch; old-era ruined portal envelope is widened and trial envelope
 * widened to +/-8.  All 7 groups are full-world Oracle validated; no version
 * currently sets kRiskEarlyUnvalidated.  Flags remain conservative risk
 * envelopes, not exact HPos corrections. */
std::uint32_t evaluateEarlyRiskVersion(std::uint64_t seed, int cx, int cz,
                                       int hp, bool haveHp, int versionId);

/* Exact 26.3 swamp-hut start prediction for the chunk.  Computes the start
 * gate (getBaseHeight + exact climate/RTree at start_y), the random horizontal
 * direction, and, when the gate passes, the exact terrain HPos/BB/spawn box.
 * A candidate whose gate fails has gate_ok=false and no HPos. */
HutPrediction predictSwampHut(std::uint64_t seed, int cx, int cz);

/* Map the product Java version registry id to its exact RTree profile:
 *   0=26.3, 1=26.2, 2=1.21.6-26.1.2, 3=1.21.5, 4=1.21.4, 5=1.21-1.21.3,
 *   6=26.4.  Returns false for non-Java / unknown ids. */
bool versionProfileSupported(int versionId);

/* Version-aware prediction.  Gate/RTree uses the version's exact tree,
 * placement/gate/orientation/HPos/BB/spawn come from the shared terrain
 * engine, and the early-risk profile is version-aware (camp only in 26.3/26.4,
 * wider envelopes for un-mapped old-era layouts).  All 7 Java groups are
 * full-world early-risk Oracle validated; no version sets
 * kRiskEarlyUnvalidated, so a clean gate-passing candidate (earlyRiskFlags ==
 * 0, hposRisk()==false) is eligible for certifiedOnly. */
HutPrediction predictSwampHutVersion(std::uint64_t seed, int cx, int cz,
                                     int versionId);

/* Direct exact search over a block rectangle: enumerate every swamp-hut
 * placement candidate whose origin (chunk min corner) lies in
 * [minX,maxX]x[minZ,maxZ], evaluate the exact start gate and exact HPos, and
 * return hits with hpos <= maxY sorted by (hpos, x, z).  This is the exact
 * candidate-enumeration path (no old phase-1 climate approximation).  It is
 * CPU-bound: each placement candidate costs a getBaseHeight + gate, and each
 * gate survivor costs a 3x3-chunk heightmap (~0.1 s here).
 *
 * Thread-safety: all mutable C-port state (noise, density, aquifer, carver,
 * gate caches) is thread-local (wf_tls.h); there is no file-scope mutable
 * state.  Independent calls on different threads are safe and are how
 * searchNativeParallel runs the search; each thread lazily (re)builds its own
 * per-seed gate/density/noise state on first use.  A single thread must not
 * interleave calls that switch seeds/tree versions concurrently (the TLS
 * state is per-thread, not per-call). */
struct ExactSearchResult {
    std::vector<HutPrediction> hits;
    std::int64_t candidates = 0;
    std::int64_t gatePasses = 0;
    std::int64_t processed = 0;
    std::int64_t total = 0;
    bool cancelled = false;
};

using ExactProgressFn = std::function<void(std::int64_t processed, std::int64_t total)>;

ExactSearchResult searchSwampHutExact(std::uint64_t seed,
                                      std::int64_t minX, std::int64_t maxX,
                                      std::int64_t minZ, std::int64_t maxZ,
                                      int maxY, bool certifiedOnly = false);

/* Version-aware exact search.  `onProgress` is invoked serially with
 * (processedRegions, totalRegions) while the search runs.  Optional
 * `liveHits`, when non-null, is incremented by 1 immediately after each hit
 * is appended to the returned result, so a progress callback can read the
 * number of hits discovered so far (monotonically non-decreasing, and equal
 * to ExactSearchResult::hits.size() once the call returns).  Hits filtered out
 * by minY/maxY/certifiedOnly are never counted; maxResults truncation is a
 * caller-side operation and does not affect the count.  Passing null keeps
 * the previous behaviour.  `worldType` selects the search gate/terrain world
 * type (B-001b): Default (existing semantics), LargeBiomes (large climate and
 * terrain), SingleSwamp (swamp gate bypassed; default climate terrain), or
 * Amplified (B-001c: default climate/RTree gate, no single bypass,
 * overworld_amplified terrain splines + slide parameters for baseheight/PSL/
 * final/HPos).  The previous thread-local gate world type is restored on
 * return. */
ExactSearchResult searchSwampHutExactVersion(std::uint64_t seed,
                                             std::int64_t minX, std::int64_t maxX,
                                             std::int64_t minZ, std::int64_t maxZ,
                                             int maxY, int versionId,
                                             bool certifiedOnly = false,
                                             int minY = -64,
                                             int prefilterMode = 0,
                                             const std::atomic<bool>* cancelRequested = nullptr,
                                             ExactProgressFn onProgress = {},
                                             std::atomic<int>* liveHits = nullptr,
                                             WorldGenType worldType = WorldGenType::Default);

} // namespace java263
} // namespace witchfinder

#endif
