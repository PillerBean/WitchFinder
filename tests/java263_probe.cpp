// Console probe / regression self-test for the Java 26.3 exact port.
//
//   witchfinder_java263_probe --selftest
//   witchfinder_java263_probe --seed <u64> --chunk <cx> <cz> [--heights file]
//   witchfinder_java263_probe --seed <u64> --chunk <cx> <cz> --heights file --no-carver --heights-only
//
// Self-test evidence:
//  * target chunk (938,-174), seed -143551518615525778: HPos -54, BB
//    [15008,-54,-2784,15016,-48,-2778], 256 heights match the tick-frozen
//    oracle FNV-1a hash bca49f70b85c4815;
//  * 5 further oracle HPos/BB cases (pair3 / pair2 / third pair / worldA /
//    partial) pass placement + gate + orientation + HPos;
//  * a real negative gate candidate (0,8) is rejected.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <chrono>
#include <string>
#include <vector>

#include "java263_predictor.h"
extern "C" {
#include "height263.h"
#include "java263_zoom.h"
#include "gate263.h"
#include "rng.h"
#include "biome_lookup_263.h"
#include "biome_lookup_262.h"
#include "biome_lookup_264.h"
#include "biome_lookup_215.h"
#include "biome_lookup_21wd.h"
#include "biome_lookup_20.h"
#include "early/java263_early.h"
}

using witchfinder::java263::HutPrediction;
using witchfinder::java263::predictSwampHut;
using witchfinder::java263::predictSwampHutVersion;
using witchfinder::java263::versionProfileSupported;
using witchfinder::java263::searchSwampHutExactVersion;
using witchfinder::java263::kRiskEarlyUnvalidated;
using witchfinder::java263::evaluateEarlyRiskVersion;
using witchfinder::java263::kRiskCamp;
using witchfinder::java263::kRiskMineshaftChunk;
using witchfinder::java263::kRiskMineshaftFootprint;
using witchfinder::java263::kRiskTrialChambers;
using witchfinder::java263::kRiskRuinedPortal;
using witchfinder::java263::kRiskOtherBeardCoarse;

namespace {

constexpr std::uint64_t kSeed = static_cast<std::uint64_t>(-143551518615525778LL);

std::uint64_t fnvHeights(const int h[256]) {
    std::uint64_t x = 1469598103934665603ULL;
    for (int i = 0; i < 256; i++) {
        x ^= static_cast<std::uint32_t>(h[i]);
        x *= 1099511628211ULL;
    }
    return x;
}

bool writeHeights(const char *path, const int h[256]) {
    FILE *f = std::fopen(path, "w");
    if (!f) return false;
    for (int i = 0; i < 256; i++) std::fprintf(f, "%d\n", h[i]);
    std::fclose(f);
    return true;
}

int failures = 0;
void check(bool ok, const std::string &what) {
    if (!ok) {
        ++failures;
        std::fprintf(stderr, "FAIL: %s\n", what.c_str());
    }
}

void printPrediction(const HutPrediction &p) {
    std::printf("chunk=%d,%d placement=%d gate=%d start_y=%d orient=%d wide_x=%d bb=[%d,%d,%d,%d,%d,%d] hpos=%d spawn=[%d,%d,%d,%d,%d,%d] risk=0x%x\n",
                p.chunk_x, p.chunk_z, p.placement_candidate ? 1 : 0, p.gate_ok ? 1 : 0,
                p.start_y, p.orientation_index, p.wide_x ? 1 : 0,
                p.x0, p.bb_min_y, p.z0, p.x1, p.bb_max_y, p.z1, p.hpos,
                p.spawn_x0, p.spawn_y0, p.spawn_z0, p.spawn_x1, p.spawn_y1, p.spawn_z1,
                p.earlyRiskFlags);
}

int selfTest() {
    std::printf("== java263 selftest (seed %llu) ==\n", (unsigned long long)kSeed);
    {
        HutPrediction p = predictSwampHut(kSeed, 938, -174);
        check(p.placement_candidate, "target placement candidate");
        check(p.gate_ok, "target gate");
        check(p.start_y == -55, "target start_y == -55");
        check(p.wide_x && p.orientation_index == 1, "target orientation EAST / 9x7");
        check(p.x0 == 15008 && p.z0 == -2784 && p.x1 == 15016 && p.z1 == -2778, "target BB x/z");
        check(p.hpos == -54, "target HPos == -54");
        check(p.bb_min_y == -54 && p.bb_max_y == -48, "target BB y");
        check(p.spawn_x0 == 15008 && p.spawn_y0 == -54 && p.spawn_z0 == -2784 &&
              p.spawn_x1 == 15016 && p.spawn_y1 == -48 && p.spawn_z1 == -2778,
              "target spawn box == piece bbox");
        check(p.earlyRiskFlags == 0, "target is early-risk clean");
        java263_ctx *ctx = java263_ctx_create(kSeed);
        int h[256];
        java263_eval_chunk(ctx, 938, -174, 1, h);
        java263_ctx_destroy(ctx);
        check(fnvHeights(h) == 0xbca49f70b85c4815ULL, "target 256-height oracle hash");
        check(h[0] == -54 && h[240] == 63 && h[251] == 61 && h[255] == 28, "target sampled heights");
        std::printf("target: hpos=%d heights_fnv=%016llx\n", p.hpos,
                    (unsigned long long)fnvHeights(h));
    }
    {
        // CORE-01: y=62 fuzzy-zoom mask needs the 6x6 quart corner table
        // (block [16cx,16cx+15] -> quart [4cx-1,4cx+4]).  Chunk 908,-214 is
        // all swamp under 6x6; the old 5x5 table returned 249/256.
        gate263_set_tree_version(GATE263_TREE_263);
        gate263_init(kSeed);
        unsigned char m[256];
        java263_zoom_swamp_mask(908, -214, m);
        int swamp = 0;
        for (int i = 0; i < 256; ++i) swamp += m[i];
        check(swamp == 256, "zoom 6x6: chunk 908,-214 mask is 256/256 swamp");
        java263_ctx *zctx = java263_ctx_create(kSeed);
        int zh[256];
        java263_eval_chunk(zctx, 961, -201, 1, zh);
        java263_ctx_destroy(zctx);
        check(zh[7] == 62, "zoom 6x6 height: 961,-201 col (7,0) == 62 (old 63)");
        check(fnvHeights(zh) == 0xdf7c6f76ca034314ULL, "zoom 6x6 height: 961,-201 hash");
    }
    struct Case { int cx, cz, hpos; bool wide; int x0, z0, x1, z1; };
    const Case cases[] = {
        {-3326, -2235, 67, false, -53216, -35760, -53210, -35752}, // pair3  (camp Beardifier)
        {-5307, 5079, 63, true, -84912, 81264, -84904, 81270},      // pair2  (village Beardifier)
        {-7358, 7978, 73, false, -117728, 127648, -117722, 127656}, // third pair
        {107, 260, 65, true, 1712, 4160, 1720, 4166},                // world_partial
    };
    for (int i = 0; i < 4; i++) {
        const Case &c = cases[i];
        HutPrediction p = predictSwampHut(kSeed, c.cx, c.cz);
        check(p.placement_candidate, "case placement");
        check(p.gate_ok, "case gate");
        check(p.wide_x == c.wide, "case orientation");
        check(p.x0 == c.x0 && p.z0 == c.z0 && p.x1 == c.x1 && p.z1 == c.z1, "case BB x/z");
        check(p.hpos == c.hpos, "case HPos");
        if (c.cx == -3326 && c.cz == -2235)
            check((p.earlyRiskFlags & 1u) != 0, "pair3 flagged for abandoned_camp");
        if (c.cx == -5307 && c.cz == 5079)
            check((p.earlyRiskFlags & 16u) != 0, "pair2 flagged for mineshaft footprint");
        if (c.cx == -5307 && c.cz == 5079) {
            check((p.earlyRiskFlags & 8u) != 0, "pair2 flagged for mineshaft chunk");
            check((p.earlyRiskFlags & 64u) != 0, "pair2 flagged for coarse other beard");
            check((p.earlyRiskFlags & 32u) == 0, "pair2 mineshaft is not above HPos");
            check((p.earlyRiskFlags & 128u) == 0,
                  "pair2 mineshaft pieces stay below every footprint column top");
        }
        if (c.cx == -7358 && c.cz == 7978)
            check(p.earlyRiskFlags == 0 && !p.hposRisk(), "third pair is early-risk clean");
        if (c.cx == 107 && c.cz == 260)
            check(p.earlyRiskFlags == 0 && !p.hposRisk(), "partial hut is early-risk clean");
        if ((c.cx == -3326 && c.cz == -2235) || (c.cx == -5307 && c.cz == 5079))
            check(p.hposRisk(), "camp/village-neighbour oracle cases are flagged for certification");
        std::printf("case %d,%d: hpos=%d orient=%d\n", c.cx, c.cz, p.hpos, p.orientation_index);
    }
    {
        HutPrediction p = predictSwampHut(kSeed, 0, 8);
        check(p.placement_candidate, "negative candidate placement");
        check(!p.gate_ok, "negative gate candidate (0,8) rejected");
    }
    {
        // Exact-search path over a small square must find the known low-Y hut.
        auto r = witchfinder::java263::searchSwampHutExact(
            kSeed, 15008 - 1000, 15008 + 1000, -2784 - 1000, -2784 + 1000, -40);
        check(r.hits.size() == 1 && r.hits[0].x0 == 15008 && r.hits[0].hpos == -54 &&
              r.hits[0].z0 == -2784, "exact search small square finds low-Y hit");
        check(r.hits.size() == 1 && !r.hits[0].earlyRisk(), "exact search hit is early-risk clean");
        check(r.candidates == 17, "exact search candidate enumeration count");
        std::printf("search small square: candidates=%lld gates=%lld hits=%zu\n",
                    (long long)r.candidates, (long long)r.gatePasses, r.hits.size());
    }
    {
        // 26.2 real 6-ary RTree: 9113 nodes / 7594 leaves; cubiomes btree262 is stale.
        check(biome262_validate_tree() == 0, "26.2 exact RTree validates (9113 nodes / 7594 leaves)");
        check(biome262_tree_order() == 6 && biome262_tree_node_count() == 9113 &&
              biome262_tree_leaf_count() == 7594, "26.2 RTree shape");
        check(gate263_tree_version() == GATE263_TREE_263, "default gate tree is 26.3");
        gate263_set_tree_version(GATE263_TREE_262);
        check(gate263_tree_version() == GATE263_TREE_262, "gate tree switched to 26.2");
        gate263_init(kSeed);
        // Oracle chunk (2000,-1994): 26.2 actual biome plains; 26.3 real tree maps the
        // same quantized target to dappled_forest.  This is the 78/1125 mismatch class.
        {
            int64_t np[6];
            gate263_climate(8002, 15, -7974, np);
            check(biome263_lookup(np) == 188, "26.3 RTree: (2000,-1994) -> dappled_forest");
            check(biome262_lookup(np) == 1, "26.2 RTree: (2000,-1994) -> plains");
            check(gate263_biome_at(8002, 15, -7974) == 1, "active gate tree uses 26.2 RTree");
        }
        {
            HutPrediction p = predictSwampHut(kSeed, 938, -174);
            check(p.placement_candidate && p.gate_ok, "26.2 target gate passes with real 26.2 RTree");
            check(p.start_y == -55 && p.hpos == -54, "26.2 target start_y/HPos == -55/-54");
            check(p.wide_x && p.orientation_index == 1 &&
                  p.x0 == 15008 && p.z0 == -2784 && p.x1 == 15016 && p.z1 == -2778,
                  "26.2 target BB/orientation");
        }
        gate263_set_tree_version(GATE263_TREE_263);
        check(gate263_tree_version() == GATE263_TREE_263, "gate tree restored to 26.3");
        gate263_init(kSeed);
    }
    {
        // 26.4 real 19-ary RTree + MC-262252 (+1 above).  1125 sampled gates
        // matched Java 26.4 GateProbe valid 1125/1125 (170 pos / 955 neg).
        check(biome264_validate_tree() == 0, "26.4 exact RTree validates (8019 nodes / 7595 leaves)");
        check(biome264_tree_order() == 19 && biome264_tree_node_count() == 8019 &&
              biome264_tree_leaf_count() == 7595 && biome264_tree_param_count() == 107,
              "26.4 RTree shape / params");
        gate263_set_tree_version(GATE263_TREE_264);
        check(gate263_tree_version() == GATE263_TREE_264, "gate tree switched to 26.4");
        gate263_init(kSeed);
        {
            int sy = gate263_start_y(15016, -2840); // chunk 938,-178 centre
            check(sy == 62, "26.4 (938,-178) start_y == 62");
            check(gate263_gate(sy, 938 * 4 + 2, -178 * 4 + 2) == 0,
                  "26.4 gate rejects (938,-178) (Java valid=false)");
        }
        {
            HutPrediction p = predictSwampHut(kSeed, 938, -174);
            check(p.placement_candidate && p.gate_ok, "26.4 target gate passes");
            check(p.start_y == -55 && p.hpos == -54, "26.4 target start_y/HPos == -55/-54");
            check(p.wide_x && p.orientation_index == 1 &&
                  p.x0 == 15008 && p.z0 == -2784 && p.x1 == 15016 && p.z1 == -2778,
                  "26.4 target BB/orientation");
        }
        gate263_set_tree_version(GATE263_TREE_263);
        gate263_init(kSeed);
    }
    {
        // Legacy 1.21.x RTrees (cubiomes real 6-ary tables).  Verified against
        // tick-freeze NBT: 1.21.5 btree215 1125/1125, 1.21.4 btree21wd and
        // 1.21.3 btree20 225/225 (target region); 26.1.2 btree215 225/225.
        struct Legacy { int version; const char *name; int (*validate)(void);
                        int (*order)(void); int (*nodes)(void); int (*leaves)(void); };
        const Legacy legacy[] = {
            {GATE263_TREE_215, "1.21.5/26.1", biome215_validate_tree, biome215_tree_order,
             biome215_tree_node_count, biome215_tree_leaf_count},
            {GATE263_TREE_21WD, "1.21.4", biome21wd_validate_tree, biome21wd_tree_order,
             biome21wd_tree_node_count, biome21wd_tree_leaf_count},
            {GATE263_TREE_20, "1.21-1.21.3", biome20_validate_tree, biome20_tree_order,
             biome20_tree_node_count, biome20_tree_leaf_count},
        };
        for (const Legacy &l : legacy) {
            check(l.validate() == 0, "legacy RTree validates");
            check(l.order() == 6 && l.nodes() == 9112 && l.leaves() == 7593,
                  "legacy RTree shape (6-ary / 9112 nodes / 7593 leaves)");
            gate263_set_tree_version(l.version);
            check(gate263_tree_version() == l.version, "gate tree switched to legacy version");
            gate263_init(kSeed);
            HutPrediction p = predictSwampHut(kSeed, 938, -174);
            check(p.placement_candidate && p.gate_ok, "legacy target gate passes");
            check(p.start_y == -55 && p.hpos == -54, "legacy target start_y/HPos == -55/-54");
            check(p.wide_x && p.orientation_index == 1 &&
                  p.x0 == 15008 && p.z0 == -2784 && p.x1 == 15016 && p.z1 == -2778,
                  "legacy target BB/orientation");
            (void)l.name;
        }
        gate263_set_tree_version(GATE263_TREE_263);
        gate263_init(kSeed);
    }
    {
    // Version-aware predictor/search API: all 11 Java groups map to their
        // exact RTree; non-26.3 early profile is explicitly unvalidated until
        // per-version early risk lands (certifiedOnly yields none there).
    check(versionProfileSupported(0) && versionProfileSupported(1) &&
          versionProfileSupported(2) && versionProfileSupported(3) &&
          versionProfileSupported(4) && versionProfileSupported(5) &&
          versionProfileSupported(6) && versionProfileSupported(7) &&
          versionProfileSupported(8) && versionProfileSupported(9) &&
          versionProfileSupported(10), "version profile map supports all 11 Java groups");
    check(!versionProfileSupported(-1) && !versionProfileSupported(11) &&
          !versionProfileSupported(100), "version profile map rejects unknown ids");
    for (int vid = 0; vid <= 10; vid++) {
            HutPrediction p = predictSwampHutVersion(kSeed, 938, -174, vid);
            check(p.placement_candidate && p.gate_ok, "versioned target gate passes");
            check(p.start_y == -55 && p.hpos == -54, "versioned target start_y/HPos");
            check(p.wide_x && p.orientation_index == 1 &&
                  p.x0 == 15008 && p.z0 == -2784 && p.x1 == 15016 && p.z1 == -2778,
                  "versioned target BB/orientation");
            check(p.earlyRiskFlags == 0 && !p.hposRisk(), "all-version target risk clean");
        }
        {
            // camp is 26.3/26.4-only: the pair3 cmp sample is flagged for camp
            // on 26.3 but must not carry the camp bit on 26.2 / 1.21.x.
            const auto e263 = evaluateEarlyRiskVersion(kSeed, -3326, -2235, 67, true, 0);
            const auto e262 = evaluateEarlyRiskVersion(kSeed, -3326, -2235, 67, true, 1);
            check((e263 & kRiskCamp) != 0, "26.3 pair3 early risk has camp bit");
            check((e262 & kRiskCamp) == 0, "26.2 early risk disables abandoned_camp");
            check((e262 & kRiskEarlyUnvalidated) == 0,
                  "26.2 early profile validated (no unvalidated marker)");
            // 26.2 full-world oracle: actual mineshaft starts at chunk 944,-173
            // with 145 pieces; the versioned native generator reproduces all
            // 145 BBs exactly (validated offline).  Its early flags must include
            // the mineshaft chunk/footprint bits.
            const auto em = evaluateEarlyRiskVersion(kSeed, 944, -173, 999, true, 1);
            check((em & kRiskMineshaftChunk) != 0, "26.2 actual mineshaft chunk flagged");
            check((em & kRiskMineshaftFootprint) != 0, "26.2 actual mineshaft footprint flagged");
            const auto et = evaluateEarlyRiskVersion(kSeed, 938, -174, -54, true, 1);
            check(et == 0, "26.2 target has no actual early features");
            // 26.2 full-world actual early structures: trial x2, ocean ruined
            // portal, snowy village.  Each placement envelope must flag its own
            // start chunk (over-approximation is allowed; misses are not).
            for (auto &tc : {std::pair<int,int>{935, -157}, std::pair<int,int>{286, -84}}) {
                const auto f = evaluateEarlyRiskVersion(kSeed, tc.first, tc.second, 999, true, 1);
                check((f & kRiskTrialChambers) != 0, "26.2 actual trial_chambers start flagged");
                check((f & kRiskEarlyUnvalidated) == 0, "26.2 trial flag has no unvalidated marker");
            }
            check((evaluateEarlyRiskVersion(kSeed, -460, 491, 999, true, 1) & kRiskRuinedPortal) != 0,
                  "26.2 actual ruined_portal start flagged");
            check((evaluateEarlyRiskVersion(kSeed, 281, -90, 999, true, 1) & kRiskOtherBeardCoarse) != 0,
                  "26.2 actual village start flagged (coarse other-beard)");
            // 1.21.5 full-world Oracle has the same actual structure starts as
            // 26.2 in the sampled regions (trial x2, ruined_portal_ocean, village,
            // mineshaft x4, swamp_hut).  Trial/village must be flagged under v=3.
            {
                const auto f = evaluateEarlyRiskVersion(kSeed, 935, -157, 999, true, 3);
                check((f & kRiskTrialChambers) != 0 && (f & kRiskEarlyUnvalidated) == 0,
                      "1.21.5 actual trial start flagged without unvalidated marker");
                check((evaluateEarlyRiskVersion(kSeed, 281, -90, 999, true, 3) & kRiskOtherBeardCoarse) != 0,
                      "1.21.5 actual village start flagged");
            }
            for (int vid : {2, 4, 5}) {
                const auto f = evaluateEarlyRiskVersion(kSeed, 935, -157, 999, true, vid);
                check((f & kRiskTrialChambers) != 0 && (f & kRiskEarlyUnvalidated) == 0,
                      "1.21.4/1.21.3/26.1.2 actual trial start flagged without unvalidated marker");
                check((evaluateEarlyRiskVersion(kSeed, 281, -90, 999, true, vid) & kRiskOtherBeardCoarse) != 0,
                      "1.21.4/1.21.3/26.1.2 actual village start flagged");
            }
            // 26.4 full-world Oracle: same early structures as 1.21.x plus an
            // actual abandoned_camp at -457,504 (forest variant).  The camp
            // placement flag must fire for it; trial and mineshaft stay covered.
            {
                const auto f = evaluateEarlyRiskVersion(kSeed, -457, 504, 999, true, 6);
                check((f & kRiskCamp) != 0, "26.4 actual abandoned_camp start flagged");
                check((evaluateEarlyRiskVersion(kSeed, 935, -157, 999, true, 6) & kRiskTrialChambers) != 0,
                      "26.4 actual trial start flagged");
                const auto fm = evaluateEarlyRiskVersion(kSeed, 944, -173, 999, true, 6);
                check((fm & kRiskMineshaftChunk) != 0 && (fm & kRiskMineshaftFootprint) != 0,
                      "26.4 actual mineshaft start flagged");
            }
        }
        {
            // CORE-02: pillagerOutpostFrequency takes BLOCK coords.  Candidate
            // 4931,-3291 has a real outpost at chunk 4931,-3293 within the
            // coarse +/-6 chunk radius; the old chunk->chunk double shift lost
            // the kRiskOtherBeardCoarse bit (0x40) and hposRisk.
            HutPrediction p = predictSwampHutVersion(kSeed, 4931, -3291, 0);
            check(p.placement_candidate && p.gate_ok, "outpost anchor candidate gate passes");
            check(p.hpos == 63, "outpost anchor candidate HPos 63");
            check((p.earlyRiskFlags & kRiskOtherBeardCoarse) != 0,
                  "outpost anchor candidate carries 0x40 coarse other-beard risk");
            check(p.hposRisk(), "outpost anchor candidate hposRisk");
        }
        for (int vid : {1, 2, 3, 4, 5, 6}) {
            auto r = searchSwampHutExactVersion(
                kSeed, 15008 - 1000, 15008 + 1000, -2784 - 1000, -2784 + 1000, -40, vid);
            check(r.hits.size() == 1 && r.hits[0].hpos == -54 && r.hits[0].x0 == 15008 &&
                  r.hits[0].z0 == -2784, "versioned exact search finds target hit");
            check(r.hits.size() == 1 && !r.hits[0].hposRisk(),
                  "all-version target hit is certified clean after early validation");
            auto rc = searchSwampHutExactVersion(
                kSeed, 15008 - 1000, 15008 + 1000, -2784 - 1000, -2784 + 1000, -40, vid, true);
            check(rc.hits.size() == 1, "all-version certifiedOnly keeps target");
        }
        auto r263 = witchfinder::java263::searchSwampHutExact(
            kSeed, 15008 - 1000, 15008 + 1000, -2784 - 1000, -2784 + 1000, -40, true);
        check(r263.hits.size() == 1 && r263.hits[0].hpos == -54, "26.3 certifiedOnly keeps target");
    }
    {
        // CORE-06: high-u nextInt(24) uses Java's wrap-around rejection
        // without signed-overflow UB.  This state's next(31) == 0x7FFFFFFF.
        lysh_lcg r;
        r.seed = 0xa9c5e77c2aa9ULL;
        check(lysh_lcg_next_int_bound(&r, 24) == 11 && r.seed == 0x42263326000bULL,
              "nextInt(24) high-u rejects and redraws (Java wrap semantics)");
    }
    if (failures == 0) {
        std::printf("PASS java263_probe_selftest\n");
        return 0;
    }
    std::printf("FAILED: %d checks\n", failures);
    return 1;
}

} // namespace

int main(int argc, char **argv) {
    std::uint64_t seed = kSeed;
    int cx = 0, cz = 0;
    bool haveChunk = false, selftest = false, useCarver = true, heightsOnly = false;
    bool printZoomSeed = false;
    bool doSearch = false;
    long long searchCx = 0, searchCz = 0, searchRadius = 0;
    int searchMaxY = -40;
    bool searchCertifiedOnly = false;
    bool dumpMineshaft = false;
    int msCx = 0, msCz = 0;
    bool doRisk = false;
    int riskCx = 0, riskCz = 0, riskHp = 0;
    bool haveRiskHp = false;
    std::string zoomMaskPath;
    std::string heightsPath;
    for (int i = 1; i < argc; i++) {
        if (std::strcmp(argv[i], "--selftest") == 0) selftest = true;
        else if (std::strcmp(argv[i], "--seed") == 0 && i + 1 < argc) seed = std::strtoull(argv[++i], nullptr, 10);
        else if (std::strcmp(argv[i], "--chunk") == 0 && i + 2 < argc) {
            cx = std::atoi(argv[++i]); cz = std::atoi(argv[++i]); haveChunk = true;
        } else if (std::strcmp(argv[i], "--heights") == 0 && i + 1 < argc) heightsPath = argv[++i];
        else if (std::strcmp(argv[i], "--no-carver") == 0) useCarver = false;
        else if (std::strcmp(argv[i], "--heights-only") == 0) heightsOnly = true;
        else if (std::strcmp(argv[i], "--zoom-seed") == 0) printZoomSeed = true;
        else if (std::strcmp(argv[i], "--zoom-mask") == 0 && i + 1 < argc) zoomMaskPath = argv[++i];
        else if (std::strcmp(argv[i], "--search") == 0 && i + 4 < argc) {
            searchCx = std::strtoll(argv[++i], nullptr, 10);
            searchCz = std::strtoll(argv[++i], nullptr, 10);
            searchRadius = std::strtoll(argv[++i], nullptr, 10);
            searchMaxY = std::atoi(argv[++i]);
            doSearch = true;
        }
        else if (std::strcmp(argv[i], "--mineshaft") == 0 && i + 2 < argc) {
            msCx = std::atoi(argv[++i]); msCz = std::atoi(argv[++i]);
            dumpMineshaft = true;
        }
        else if (std::strcmp(argv[i], "--risk") == 0 && i + 2 < argc) {
            riskCx = std::atoi(argv[++i]); riskCz = std::atoi(argv[++i]);
            doRisk = true;
        }
        else if (std::strcmp(argv[i], "--hp") == 0 && i + 1 < argc) {
            riskHp = std::atoi(argv[++i]); haveRiskHp = true;
        }
        else if (std::strcmp(argv[i], "--certified-only") == 0) searchCertifiedOnly = true;
        else { std::fprintf(stderr, "unknown/incomplete arg: %s\n", argv[i]); return 2; }
    }
    if (selftest) return selfTest();
    if (dumpMineshaft) {
        Java263PieceBox boxes[1024];
        int n = java263_mineshaft_pieces(seed, msCx, msCz, boxes, 1024);
        std::printf("mineshaft chunk=%d,%d pieces=%d\n", msCx, msCz, n);
        for (int i = 0; i < n; i++)
            std::printf("piece %d bb=%d,%d,%d,%d,%d,%d\n", i,
                        boxes[i].x0, boxes[i].y0, boxes[i].z0,
                        boxes[i].x1, boxes[i].y1, boxes[i].z1);
        return 0;
    }
    if (doRisk) {
        const std::uint32_t f = witchfinder::java263::evaluateEarlyRisk(
            seed, riskCx, riskCz, riskHp, haveRiskHp);
        std::printf("chunk=%d,%d early_flags=0x%x\n", riskCx, riskCz, f);
        return 0;
    }
    if (doSearch) {
        const auto t0 = std::chrono::steady_clock::now();
        auto result = witchfinder::java263::searchSwampHutExact(
            seed, searchCx - searchRadius, searchCx + searchRadius,
            searchCz - searchRadius, searchCz + searchRadius, searchMaxY,
            searchCertifiedOnly);
        const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::printf("search center=%lld,%lld radius=%lld maxY=%d candidates=%lld gates=%lld hits=%zu elapsed=%.3fs\n",
                    searchCx, searchCz, searchRadius, searchMaxY,
                    (long long)result.candidates, (long long)result.gatePasses,
                    result.hits.size(), sec);
        for (const auto &h : result.hits)
            std::printf("hit x=%d y=%d z=%d orient=%d bb=[%d,%d,%d,%d,%d,%d] risk=0x%x\n",
                        h.x0, h.hpos, h.z0, h.orientation_index,
                        h.x0, h.bb_min_y, h.z0, h.x1, h.bb_max_y, h.z1, h.earlyRiskFlags);
        return 0;
    }
    if (printZoomSeed) {
        std::printf("zoom_seed=%llu (0x%llx)\n",
                    (unsigned long long)java263_obfuscate_seed(seed),
                    (unsigned long long)java263_obfuscate_seed(seed));
    }
    if (!haveChunk) {
        if (printZoomSeed) return 0;
        std::fprintf(stderr, "usage: %s --selftest | --chunk CX CZ [--seed S] [--heights PATH] [--no-carver] [--heights-only]\n", argv[0]);
        return 2;
    }
    if (!heightsOnly) printPrediction(predictSwampHut(seed, cx, cz));
    if (!zoomMaskPath.empty()) {
        gate263_init(seed);
        unsigned char m[256];
        java263_zoom_swamp_mask(cx, cz, m);
        FILE *zf = std::fopen(zoomMaskPath.c_str(), "wb");
        if (!zf) return 1;
        std::fwrite(m, 1, 256, zf);
        std::fclose(zf);
    }
    if (!heightsPath.empty()) {
        java263_ctx *ctx = java263_ctx_create(seed);
        if (!ctx) { std::fprintf(stderr, "ctx alloc failed\n"); return 1; }
        int h[256];
        java263_eval_chunk(ctx, cx, cz, useCarver ? 1 : 0, h);
        java263_ctx_destroy(ctx);
        if (!writeHeights(heightsPath.c_str(), h)) { std::fprintf(stderr, "cannot write %s\n", heightsPath.c_str()); return 1; }
        std::printf("heights=%s fnv=%016llx carver=%d\n", heightsPath.c_str(),
                    (unsigned long long)fnvHeights(h), useCarver ? 1 : 0);
    }
    return 0;
}
