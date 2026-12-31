#include "java263_predictor.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <utility>

extern "C" {
#include "rng.h"
#include "gate263.h"
#include "height263.h"
#include "density263.h"
#include "early/java263_early.h"
}

namespace witchfinder {
namespace java263 {
namespace {

// java.util.Random / LegacyRandomSource (48-bit LCG), via the port's rng.c.
struct JavaRandom {
    lysh_lcg r;
    explicit JavaRandom(std::uint64_t seed) { lysh_lcg_set_seed(&r, seed); }
    int nextBits(int bits) { return lysh_lcg_next_bits(&r, bits); }
    int nextInt(int bound) { return lysh_lcg_next_int_bound(&r, bound); }
    std::uint64_t nextLong() { return lysh_lcg_next_long(&r); }
    double nextDouble() {
        const std::uint64_t a = static_cast<std::uint64_t>(nextBits(26));
        const std::uint64_t b = static_cast<std::uint64_t>(nextBits(27));
        return static_cast<double>((a << 27) + b) / 9007199254740992.0;
    }
};

JavaRandom largeFeatureSeed(std::uint64_t seed, int cx, int cz) {
    JavaRandom r(seed);
    const std::uint64_t a = r.nextLong();
    const std::uint64_t b = r.nextLong();
    const std::uint64_t s = a * static_cast<std::uint64_t>(static_cast<std::int64_t>(cx)) ^
                           b * static_cast<std::uint64_t>(static_cast<std::int64_t>(cz)) ^ seed;
    return JavaRandom(s);
}

int floorDiv(int a, int b) {
    int q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) --q;
    return q;
}

std::int64_t floorDiv64(std::int64_t a, std::int64_t b) {
    std::int64_t q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) --q;
    return q;
}

std::pair<int, int> candidateChunk(std::uint64_t seed, std::int64_t gx, std::int64_t gz) {
    const std::uint64_t s = seed +
        static_cast<std::uint64_t>(gx) * 341873128712ULL +
        static_cast<std::uint64_t>(gz) * 132897987541ULL + 14357620ULL;
    JavaRandom r(s);
    return {static_cast<int>(gx * 32 + r.nextInt(24)),
            static_cast<int>(gz * 32 + r.nextInt(24))};
}

bool isRandomSpreadChunk(std::uint64_t seed, int cx, int cz,
                         int spacing, int separation, int salt) {
    const int gx = floorDiv(cx, spacing), gz = floorDiv(cz, spacing);
    const std::uint64_t s = seed +
        static_cast<std::uint64_t>(static_cast<std::int64_t>(gx)) * 341873128712ULL +
        static_cast<std::uint64_t>(static_cast<std::int64_t>(gz)) * 132897987541ULL +
        static_cast<std::uint64_t>(salt);
    JavaRandom r(s);
    const int limit = spacing - separation;
    return gx * spacing + r.nextInt(limit) == cx &&
           gz * spacing + r.nextInt(limit) == cz;
}

bool pillagerOutpostFrequency(std::uint64_t seed, int source_x, int source_z) {
    // 26.3 legacy_type_1: cx = source_x >> 4; cz = source_z >> 4;
    // random = JavaRandom(cx ^ (cz << 4) ^ seed); next(32); nextInt(5) == 0.
    const int cx = source_x >> 4, cz = source_z >> 4;
    const std::uint64_t s = static_cast<std::uint64_t>(cx) ^
                            (static_cast<std::uint64_t>(cz) << 4) ^ seed;
    JavaRandom r(s);
    (void)r.nextBits(32);
    return r.nextInt(5) == 0;
}

bool boxIntersects(int ax0, int az0, int ax1, int az1, int bx0, int bz0, int bx1, int bz1) {
    return !(ax1 < bx0 || ax0 > bx1 || az1 < bz0 || az0 > bz1);
}

/* Early-structure / Beardifier risk (see header). */
std::uint32_t earlyRiskFlagsFor(std::uint64_t seed, int hcx, int hcz,
                                int fp_x0, int fp_z0, int fp_x1, int fp_z1, int hp,
                                const int *heights, int versionId) {
    std::uint32_t flags = 0;
    // abandoned_camp exists in 26.3/26.4 only.  For older versions this flag
    // must stay clear (the class / structure set is absent).
    if (versionId == 0 || versionId == 6) {
        // total bbox covers exactly its 2x2 NW chunk block, so a camp whose
        // start is one of these four chunks can reach the hut.
        const int dx[4] = {0, 1, 0, 1};
        const int dz[4] = {0, 0, 1, 1};
        for (int i = 0; i < 4; i++) {
            const int cx = hcx + dx[i], cz = hcz + dz[i];
            if (isRandomSpreadChunk(seed, cx, cz, 37, 8, 91231127)) {
                flags |= kRiskCamp;
                break;
            }
        }
    }
    // ruined_portal_swamp: 26.3 uses the proven 2x2 NW chunk reach.  Older
    // layouts are not yet piece-mapped, so for 26.2/1.21.x use a wider 3x3
    // origin envelope (conservative over-approximation).  The placement set
    // also contains non-swamp ruined portals, so this already over-approximates.
    {
        const int reach = (versionId == 0 || versionId == 6) ? 1 : 2;
        bool ruined = false;
        for (int dx = 0; dx <= reach && !ruined; dx++)
            for (int dz = 0; dz <= reach; dz++)
                if (isRandomSpreadChunk(seed, hcx + dx, hcz + dz, 40, 15, 34222645)) {
                    ruined = true;
                    break;
                }
        if (ruined) flags |= kRiskRuinedPortal;
    }
    // trial_chambers: no native piece geometry; 26.3 uses the empirical chunk
    // envelope from the four oracle samples (rel chunk x[-4,4], z[-5,5]).
    // 26.2 is validated against actual trial starts, but 1.21.x/26.4 layouts
    // are not independently mapped; for every non-26.3 version use a wider
    // +/-8 chunk envelope (conservative over-approximation).
    // B-003: trial chambers were added in 1.21 (24w20a etc); none of the older
    // B-003 groups (ids 7..10 = 1.18–1.20.6) has them.  Previously this loop
    // ran for every non-26.3 version and could flag false trial risk on old
    // hits (dropping them from certifiedOnly).
    if (versionId >= 0 && versionId <= 6) {
        const int trialReach = (versionId == 0) ? 5 : 8;
        bool trial = false;
        for (int cx = hcx - trialReach; cx <= hcx + trialReach && !trial; cx++)
            for (int cz = hcz - trialReach; cz <= hcz + trialReach; cz++)
                if (isRandomSpreadChunk(seed, cx, cz, 34, 12, 94251327)) { trial = true; break; }
        if (trial) flags |= kRiskTrialChambers;
    }
    // Other Beardifier-capable structures: coarse placement-radius flags only
    // (deliberately over-approximate; geometry is not modelled).
    {
        bool other = false;
        for (int cx = hcx - 6; cx <= hcx + 6 && !other; cx++)
            for (int cz = hcz - 6; cz <= hcz + 6; cz++)
                if (isRandomSpreadChunk(seed, cx, cz, 34, 8, 10387312)) { other = true; break; } // villages
        // B-003: trail ruins exist in 1.20+ (ids 0..7), not in 1.19.x/1.18.
        if (versionId >= 0 && versionId <= 7) {
            for (int cx = hcx - 6; cx <= hcx + 6 && !other; cx++)
                for (int cz = hcz - 6; cz <= hcz + 6; cz++)
                    if (isRandomSpreadChunk(seed, cx, cz, 34, 8, 83469867)) { other = true; break; } // trail_ruins
        }
        for (int cx = hcx - 6; cx <= hcx + 6 && !other; cx++)
            for (int cz = hcz - 6; cz <= hcz + 6; cz++)
                if (isRandomSpreadChunk(seed, cx, cz, 32, 8, 165745296) &&
                    // pillagerOutpostFrequency takes BLOCK coordinates (it
                    // shifts >>4 itself); cx/cz above are chunk coordinates.
                    pillagerOutpostFrequency(seed, cx * 16, cz * 16)) { other = true; break; } // outposts
        // B-003: ancient cities exist in 1.19+ (ids 0..9), not in 1.18.
        if (versionId >= 0 && versionId <= 9) {
            for (int cx = hcx - 8; cx <= hcx + 8 && !other; cx++)
                for (int cz = hcz - 8; cz <= hcz + 8; cz++)
                    if (isRandomSpreadChunk(seed, cx, cz, 24, 8, 20083232)) { other = true; break; } // ancient_cities
        }
        if (other) flags |= kRiskOtherBeardCoarse;
    }
    // mineshaft: exact 26.3 piece geometry.  Placement is frequency 0.004
    // via legacy_type_3; pieces can reach +-6 chunks around the start.
    // Flags follow early263 precisely: chunk = any piece bbox intersects the
    // hut chunk; footprint = any piece bbox intersects the hut footprint;
    // aboveHp = such a footprint piece has maxY >= terrain HPos.
    const int chunk_x0 = hcx * 16, chunk_z0 = hcz * 16;
    for (int cx = hcx - 6; cx <= hcx + 6; cx++)
        for (int cz = hcz - 6; cz <= hcz + 6; cz++) {
            JavaRandom r = largeFeatureSeed(seed, cx, cz);
            Java263PieceBox boxes[1024];
            int n, i;
            if (!(r.nextDouble() < 0.004)) continue;
            n = java263_mineshaft_pieces_version(seed, cx, cz, versionId, boxes, 1024);
            for (i = 0; i < n; i++) {
                if (boxIntersects(boxes[i].x0, boxes[i].z0, boxes[i].x1, boxes[i].z1,
                                  chunk_x0, chunk_z0, chunk_x0 + 15, chunk_z0 + 15))
                    flags |= kRiskMineshaftChunk;
                if (boxIntersects(boxes[i].x0, boxes[i].z0, boxes[i].x1, boxes[i].z1,
                                  fp_x0, fp_z0, fp_x1, fp_z1)) {
                    flags |= kRiskMineshaftFootprint;
                    if (boxes[i].y1 >= hp) flags |= kRiskMineshaftAboveHp;
                    /* Sound per-column reach test: if the piece stays below
                     * every column top in its x/z intersection, its writes
                     * cannot raise the heightmap; otherwise flag it. */
                    if (!heights) {
                        flags |= kRiskMineshaftReachesTop;
                    } else {
                        const int x0 = std::max(boxes[i].x0, fp_x0);
                        const int x1 = std::min(boxes[i].x1, fp_x1);
                        const int z0 = std::max(boxes[i].z0, fp_z0);
                        const int z1 = std::min(boxes[i].z1, fp_z1);
                        bool reaches = false;
                        for (int z = z0; z <= z1 && !reaches; z++)
                            for (int x = x0; x <= x1; x++)
                                if (heights[(x & 15) + (z & 15) * 16] <= boxes[i].y1) {
                                    reaches = true;
                                    break;
                                }
                        if (reaches) flags |= kRiskMineshaftReachesTop;
                    }
                }
            }
        }
    return flags;
}

} // namespace

std::uint32_t evaluateEarlyRisk(std::uint64_t seed, int cx, int cz,
                                int hp, bool haveHp) {
    JavaRandom r = largeFeatureSeed(seed, cx, cz);
    const int orientation = r.nextInt(4);
    const bool wide_x = orientation == 1 || orientation == 3;
    const int x0 = cx * 16, z0 = cz * 16;
    const int x1 = x0 + (wide_x ? 8 : 6), z1 = z0 + (wide_x ? 6 : 8);
    return earlyRiskFlagsFor(seed, cx, cz, x0, z0, x1, z1,
                             haveHp ? hp : 0x7fffffff, nullptr, 0);
}

std::uint32_t evaluateEarlyRiskVersion(std::uint64_t seed, int cx, int cz,
                                       int hp, bool haveHp, int versionId) {
    if (!versionProfileSupported(versionId)) return 0;
    JavaRandom r = largeFeatureSeed(seed, cx, cz);
    const int orientation = r.nextInt(4);
    const bool wide_x = orientation == 1 || orientation == 3;
    const int x0 = cx * 16, z0 = cz * 16;
    const int x1 = x0 + (wide_x ? 8 : 6), z1 = z0 + (wide_x ? 6 : 8);
    std::uint32_t flags = earlyRiskFlagsFor(
        seed, cx, cz, x0, z0, x1, z1, haveHp ? hp : 0x7fffffff, nullptr, versionId);
    return flags;
}

bool isSwampHutPlacementCandidate(std::uint64_t seed, int cx, int cz) {
    // RandomSpreadStructurePlacement(spacing=32, separation=8, salt=14357620),
    // frequency 1.0; getPotentialStructureChunk on the linear grid.
    const int gx = floorDiv(cx, 32);
    const int gz = floorDiv(cz, 32);
    const auto c = candidateChunk(seed, gx, gz);
    return c.first == cx && c.second == cz;
}

static void swampHutFootprintCenter(std::uint64_t seed, int cx, int cz, int& bx, int& bz) {
    JavaRandom r = largeFeatureSeed(seed, cx, cz);
    const int orientation = r.nextInt(4);
    const bool wideX = orientation == 1 || orientation == 3;
    const int x0 = cx * 16, z0 = cz * 16;
    const int x1 = x0 + (wideX ? 8 : 6);
    const int z1 = z0 + (wideX ? 6 : 8);
    bx = (x0 + x1) / 2;
    bz = (z0 + z1) / 2;
}

int swampHutFootprintCenterBaseY(std::uint64_t seed, int cx, int cz) {
    int bx = 0, bz = 0;
    swampHutFootprintCenter(seed, cx, cz, bx, bz);
    return gate263_start_y(bx, bz);
}

int swampHutFootprintCenterLowYQuick(std::uint64_t seed, int cx, int cz, int probeY) {
    int bx = 0, bz = 0;
    swampHutFootprintCenter(seed, cx, cz, bx, bz);
    return d263_final_get(bx, probeY, bz) <= 0.0f;
}

int swampHutFootprintCenterPsl(std::uint64_t seed, int cx, int cz) {
    int bx = 0, bz = 0;
    swampHutFootprintCenter(seed, cx, cz, bx, bz);
    return static_cast<int>(d263_psl_get(bx, bz));
}

namespace {

// Fast-tier swamp gate, equivalent to the 9-leaf union decision tree used by
// the GPU prefilter, reordered by noise cost: erosion -> temperature (cheap)
// -> ridge -> continentalness (expensive).  Bit-identical quantized rules to
// the GPU kernel's swamp_conditions_eval().
bool fastSwampClimatePass(int bx, int bz) {
    // Staged gate: the shift (offset noise) is computed once and each field
    // only after the previous field's threshold accepted the candidate.  The
    // field values/thresholds are exactly those of the four d263_*_get calls
    // this replaces, so the accept/reject decision is bit-identical.
    d263_climate_pos climate;
    d263_climate_begin(bx, bz, &climate);
    // Erosion gate with a sound partial-sum early exit (same decision as the
    // explicit in-range + 10000-quantisation checks it replaces).
    if (!d263_climate_erosion_gate(&climate)) return false;
    const float temp = d263_climate_temperature(&climate);
    const long tempQ = static_cast<long>(temp * 10000.0f);
    if (tempQ < -4499 || tempQ > 2000) return false;
    const float ridge = d263_climate_ridge(&climate);
    const long ridgeQ = static_cast<long>(ridge * 10000.0f);
    if (!(ridgeQ <= -9328 || (ridgeQ >= -4000 && ridgeQ <= 4000) || ridgeQ >= 9354))
        return false;
    const float cont = d263_climate_continent(&climate);
    const long contQ = static_cast<long>(cont * 10000.0f);
    if (contQ < -1100) return false;
    return true;
}

// High-y entrance low-Y proxy (fast tier only, same thresholds as GPU).
bool fastLowYEntrancePass(int bx, int bz) {
    static const int ys[5] = {40, 45, 50, 55, 60};
    static const float thr[5] = {0.02181167f, 0.01153287f, -0.000595f,
                                 -0.01999721f, -0.04002222f};
    for (int q = 0; q < 5; q++) {
        if (d263_entrances_get(bx, ys[q], bz) > thr[q]) return false;
    }
    return true;
}

} // namespace

std::pair<int, int> swampHutPlacementCandidateChunk(std::uint64_t seed,
                                                    std::int64_t gx,
                                                    std::int64_t gz) {
    return candidateChunk(seed, gx, gz);
}

namespace {

// Fast-tier (lossy) erosion screen calibrated across all 6 RTree trees.  The
// observed swamp erosion values sit in [0.550, 1.184]; using a wider window
// keeps the oracle/ref recall while rejecting most non-swamp candidates before
// evaluating the other five climate noise fields.
constexpr float kFastErosionMin = 0.50f;
constexpr float kFastErosionMax = 1.30f;

int treeForVersionId(int versionId) {
    switch (versionId) {
        case 0: return GATE263_TREE_263; // 26.3
        case 1: return GATE263_TREE_262; // 26.2
        case 2: return GATE263_TREE_215; // 1.21.6-26.1.2
        case 3: return GATE263_TREE_215; // 1.21.5
        case 4: return GATE263_TREE_21WD; // 1.21.4
        case 5: return GATE263_TREE_20;   // 1.21-1.21.3
        case 6: return GATE263_TREE_264;  // 26.4
        case 7: return GATE263_TREE_120;  // 1.20-1.20.6
        case 8: return GATE263_TREE_194;  // 1.19.3-1.19.4
        case 9: return GATE263_TREE_192;  // 1.19-1.19.2
        case 10: return GATE263_TREE_18;  // 1.18-1.18.2
        default: return -1;
    }
}

/* The active tree must already be selected by the caller.  `reusableCtx` is an
 * optional context with the same seed (search reuses one across candidates);
 * `knownCandidate` skips re-deriving the placement candidate that the exact
 * search loop already computed. */
HutPrediction predictSwampHutTree(std::uint64_t seed, int cx, int cz, int versionId,
                                  java263_ctx *reusableCtx = nullptr,
                                  bool knownCandidate = false) {
    HutPrediction p;
    p.chunk_x = cx;
    p.chunk_z = cz;
    p.placement_candidate = knownCandidate || isSwampHutPlacementCandidate(seed, cx, cz);
    if (!p.placement_candidate) return p;

    JavaRandom r = largeFeatureSeed(seed, cx, cz);
    p.orientation_index = r.nextInt(4); // Plane.HORIZONTAL: N,E,S,W
    p.wide_x = p.orientation_index == 1 || p.orientation_index == 3;
    p.x0 = cx * 16;
    p.z0 = cz * 16;
    p.x1 = p.x0 + (p.wide_x ? 8 : 6);
    p.z1 = p.z0 + (p.wide_x ? 6 : 8);

    // The gate path uses the seed-global density/aquifer state directly (the
    // context object is only a buffer bundle for terrain evaluation).  Init
    // the seed here so gate evaluation works even before any ctx is created.
    gate263_init(seed);
    const int centerX = cx * 16 + 8;
    const int centerZ = cz * 16 + 8;
    p.start_y = gate263_start_y(centerX, centerZ);
    p.gate_ok = gate263_gate(p.start_y, 4 * cx + 2, 4 * cz + 2) != 0;
    if (!p.gate_ok) return p;

    // Context allocation (~3 MB) is only needed after the gate passes; the
    // start gate uses the seed-global density/aquifer state directly.  Exact
    // search rejects most placement candidates at the gate, so this avoids
    // allocating/zeroing a context for every rejection.
    std::unique_ptr<java263_ctx, void (*)(java263_ctx *)> ownedCtx(nullptr, java263_ctx_destroy);
    java263_ctx *rawCtx = reusableCtx;
    if (!rawCtx) {
        ownedCtx.reset(java263_ctx_create(seed));
        rawCtx = ownedCtx.get();
        if (!rawCtx) return p;
    }

    int heights[256];
    java263_eval_chunk_footprint(rawCtx, cx, cz, 1, heights);
    p.hpos = java263_mean_height(heights, p.x0, p.z0, p.x1, p.z1);
    p.bb_min_y = p.hpos;
    p.bb_max_y = p.hpos + 6; // SwampHutPiece is 7 blocks tall (y size = 7)
    p.spawn_x0 = p.x0;
    p.spawn_y0 = p.bb_min_y;
    p.spawn_z0 = p.z0;
    p.spawn_x1 = p.x1;
    p.spawn_y1 = p.bb_max_y;
    p.spawn_z1 = p.z1;
    p.earlyRiskFlags = earlyRiskFlagsFor(seed, cx, cz, p.x0, p.z0, p.x1, p.z1,
                                         p.hpos, heights, versionId);
    return p;
}

} // namespace

bool versionProfileSupported(int versionId) {
    return treeForVersionId(versionId) >= 0;
}

HutPrediction predictSwampHut(std::uint64_t seed, int cx, int cz) {
    return predictSwampHutVersion(seed, cx, cz, 0);
}

HutPrediction predictSwampHutVersion(std::uint64_t seed, int cx, int cz,
                                     int versionId) {
    const int tree = treeForVersionId(versionId);
    if (tree < 0) return HutPrediction{};
    const int previous = gate263_tree_version();
    const int previousWorldType = gate263_world_type();
    gate263_set_tree_version(tree);
    // Public prediction entry points keep default world-type semantics; the
    // search and context entry points honour the caller-selected world type.
    gate263_set_world_type(static_cast<int>(WorldGenType::Default));
    HutPrediction p = predictSwampHutTree(seed, cx, cz, versionId);
    gate263_set_tree_version(previous);
    gate263_set_world_type(previousWorldType);
    return p;
}

int gateTreeForVersion(int versionId) {
    return treeForVersionId(versionId);
}

HutPrediction predictSwampHutWithContext(std::uint64_t seed, int cx, int cz,
                                         int versionId, java263_ctx* ctx) {
    return predictSwampHutTree(seed, cx, cz, versionId, ctx, true);
}

ExactSearchResult searchSwampHutExact(std::uint64_t seed,
                                      std::int64_t minX, std::int64_t maxX,
                                      std::int64_t minZ, std::int64_t maxZ,
                                      int maxY, bool certifiedOnly) {
    return searchSwampHutExactVersion(seed, minX, maxX, minZ, maxZ, maxY, 0,
                                      certifiedOnly);
}

ExactSearchResult searchSwampHutExactVersion(std::uint64_t seed,
                                             std::int64_t minX, std::int64_t maxX,
                                             std::int64_t minZ, std::int64_t maxZ,
                                             int maxY, int versionId,
                                             bool certifiedOnly, int minY,
                                             int prefilterMode,
                                             const std::atomic<bool>* cancelRequested,
                                             ExactProgressFn onProgress,
                                             std::atomic<int>* liveHits,
                                             WorldGenType worldType) {
    ExactSearchResult result;
    const int tree = treeForVersionId(versionId);
    if (tree < 0 || minX > maxX || minZ > maxZ) return result;
    // Accept Default/LargeBiomes/SingleSwamp/Amplified.  Amplified is a real
    // world type here: default climate prefilter + normal gate263 precheck/gate
    // (no single bypass), and HPos/PSL/baseheight go through d263 amplified.
    const WorldGenType effectiveWorldType =
        (worldType == WorldGenType::LargeBiomes ||
         worldType == WorldGenType::SingleSwamp ||
         worldType == WorldGenType::Amplified)
            ? worldType
            : WorldGenType::Default;
    const int previous = gate263_tree_version();
    const int previousWorldType = gate263_world_type();
    gate263_set_tree_version(tree);
    gate263_set_world_type(static_cast<int>(effectiveWorldType));
    std::unique_ptr<java263_ctx, void (*)(java263_ctx *)> sharedCtx(
        java263_ctx_create(seed), java263_ctx_destroy);
    const std::int64_t minCx = floorDiv64(minX, 16), maxCx = floorDiv64(maxX, 16);
    const std::int64_t minCz = floorDiv64(minZ, 16), maxCz = floorDiv64(maxZ, 16);
    const std::int64_t minGx = floorDiv64(minCx, 32), maxGx = floorDiv64(maxCx, 32);
    const std::int64_t minGz = floorDiv64(minCz, 32), maxGz = floorDiv64(maxCz, 32);
    const std::int64_t gxCount = maxGx - minGx + 1;
    const std::int64_t gzCount = maxGz - minGz + 1;
    const std::int64_t totalGrid = gxCount * gzCount;
    std::int64_t processedGrid = 0;
    result.total = totalGrid;
    for (std::int64_t gx = minGx; gx <= maxGx; gx++) {
        if (cancelRequested && cancelRequested->load(std::memory_order_relaxed)) {
            result.cancelled = true;
            break;
        }
        for (std::int64_t gz = minGz; gz <= maxGz; gz++) {
            if (cancelRequested && cancelRequested->load(std::memory_order_relaxed)) {
                result.cancelled = true;
                break;
            }
            // Progress counts every placement region, including regions skipped
            // by prefilter/out-of-bounds checks (otherwise a sparse prefilter
            // would report no progress until very late).
            ++processedGrid;
            if (onProgress && ((processedGrid & 1023) == 0)) onProgress(processedGrid, totalGrid);
            const auto c = candidateChunk(seed, gx, gz);
            const int cx = c.first, cz = c.second;
            if (cx < minCx || cx > maxCx || cz < minCz || cz > maxCz) continue;
            const std::int64_t ox = static_cast<std::int64_t>(cx) * 16;
            const std::int64_t oz = static_cast<std::int64_t>(cz) * 16;
            if (ox < minX || ox > maxX || oz < minZ || oz > maxZ) continue;
            ++result.candidates;
            // Exhaustive mode may only use lossless pruning.  The real
            // SwampHutStructure precheck (any quartY in the chunk-centre
            // terrain column is swamp) is a necessary condition for the final
            // gate, so a false result can never hide a real hut.
            if (prefilterMode == 1) {
                // Exhaustive tier: only lossless SwampHutStructure precheck.
                // Single-swamp: every column is swamp, so skip the sampler.
                if (effectiveWorldType != WorldGenType::SingleSwamp &&
                    !gate263_precheck(4 * cx + 2, 4 * cz + 2))
                    continue;
            } else if (prefilterMode == 2) {
                // Native fast tier: cheap lossy native biome sniff at a fixed
                // swamp-typical quart Y (block 56..59), then the baseheight at
                // the actual footprint centre (orientation/BB from the same
                // RNG).  Validated: 11/11 public references pass, default range
                // keeps only the target among 1,048,576 candidates.  This is
                // lossy and is never used by the exhaustive tier.
                const int qx = 4 * cx + 2;
                const int qz = 4 * cz + 2;
                const int bx = qx * 4;
                const int bz = qz * 4;
                // Fast swamp gate: same union-tree conditions as GPU, with the
                // cheaper fields first (erosion -> temp -> ridge -> cont).
                // Single-swamp: the biome gate is bypassed (always swamp), so
                // only the low-Y proxies below filter; they use default
                // climate (d263 world type is default for SingleSwamp).
                if (effectiveWorldType != WorldGenType::SingleSwamp &&
                    !fastSwampClimatePass(bx, bz))
                    continue;
                if (maxY <= 0) {
                    // Fast-tier low-Y proxy shared with the GPU path (the GPU
                    // pipeline uses the same entrance+PSL filter for every
                    // maxY <= 0, not just <= -40): entrance(y=40..60) +
                    // PSL>=56, then the baseheight column.  Validated on all 11
                    // public references, the -40 oracle ranges, and all 68
                    // full-map GPU -10 hits; lossy by design and never used by
                    // exhaustive mode.  (The old final_get probe at maxY+8 was
                    // the hot spot for -10: 1469 candidates/pass vs 58 here.)
                    int fbx = 0, fbz = 0;
                    swampHutFootprintCenter(seed, cx, cz, fbx, fbz);
                    if (!fastLowYEntrancePass(fbx, fbz)) continue;
                    if (d263_psl_get(fbx, fbz) < 56.0f) continue;
                    if (swampHutFootprintCenterBaseY(seed, cx, cz) > maxY + 16) continue;
                } else {
                    // Y > 0 keeps the original generic fast proxy.
                    const int probeY = std::clamp(maxY + 8, -64, 319);
                    if (!swampHutFootprintCenterLowYQuick(seed, cx, cz, probeY)) continue;
                    if (swampHutFootprintCenterBaseY(seed, cx, cz) > maxY + 16) continue;
                }
            }
            HutPrediction p = predictSwampHutTree(seed, cx, cz, versionId, sharedCtx.get(), true);
            if (p.gate_ok) ++result.gatePasses;
            if (p.gate_ok && p.hpos >= minY && p.hpos <= maxY &&
                (!certifiedOnly || !p.hposRisk())) {
                result.hits.push_back(p);
                // Live progress: count the hit as soon as it is known.  The
                // shared atomic lets runJava263ExactSearch report accurate
                // in-flight hits without reading the not-yet-returned result.
                if (liveHits) liveHits->fetch_add(1, std::memory_order_relaxed);
            }
        }
        if (result.cancelled) break;
        if (onProgress && (gzCount > 1024 || gx == maxGx)) onProgress(processedGrid, totalGrid);
    }
    result.processed = processedGrid;
    std::sort(result.hits.begin(), result.hits.end(),
              [](const HutPrediction &a, const HutPrediction &b) {
                  if (a.hpos != b.hpos) return a.hpos < b.hpos;
                  if (a.x0 != b.x0) return a.x0 < b.x0;
                  return a.z0 < b.z0;
              });
    gate263_set_tree_version(previous);
    gate263_set_world_type(previousWorldType);
    return result;
}

} // namespace java263
} // namespace witchfinder
