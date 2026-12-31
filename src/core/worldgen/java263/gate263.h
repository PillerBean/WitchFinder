/* 26.3 end-to-end swamp-hut biome gate (climate sampling + exact RTree).
 *
 * Chain implemented here (lookup layer only; see ../README.md and ../../port/REPORT.md):
 *   Climate.Sampler.sample(qx,qy,qz):
 *       bx = qx<<2, by = qy<<2, bz = qz<<2  (QuartPos.toBlock)
 *       f[0..5] = d263_temperature_get, vegetation_get, continents_get,
 *                 erosion_get, depth_get, ridges_get  (float32 sampleValue)
 *       np[i] = (int64_t)(f[i] * 10000.0f)   (Java Climate.quantizeCoord, float multiply)
 *   MultiNoiseBiomeSource.getNoiseBiome(target) -> exact 26.3 19-ary RTree lookup
 *       (biome263_lookup; swamp == 6).
 *
 * The real SwampHutStructure uses onTopOfChunkCenter: start_y = getBaseHeight(
 * WORLD_SURFACE_WG) - 1, and tests the biome at QuartPos.fromBlock(startPos):
 *   qx = blockCenterX>>2, qz = blockCenterZ>>2, qy = start_y>>2 (floor for negatives).
 * `gate263_gate(start_y, qx, qz)` is that final condition.  `gate263_precheck(qx,qz)`
 * reproduces Structure.couldValidBiomeExistInTerrainColumn (any quartY from
 * minY-1=-65 -> -17 to maxY=320 -> 80 is swamp); it is only a fast-fail and does
 * not change the final gate on the 353-candidate corpus.
 *
 * Requires calling gate263_init(seed) before any climate/baseheight call.
 */
#ifndef GATE263_H
#define GATE263_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GATE263_CORPUS_SEED ((uint64_t)(-143551518615525778LL))
#define GATE263_BIOME_SWAMP 6

/* Exact RTree used by gate/precheck/biome lookups.  The 26.3 climate sampler
 * plus a version's own real RTree is byte-exact for the tested 26.2/1.21.5
 * points (0/1125 mismatches vs NBT biomes); see docs/research/
 * java-versions-oracle-reuse.md.  Selection is thread-local (wf_tls.h), like
 * the rest of the mutable C-port state; default is 26.3.  gate263_init keeps
 * it.  Each worker thread in the parallel search selects its own tree. */
#define GATE263_TREE_263 0
#define GATE263_TREE_262 1
#define GATE263_TREE_264 2
#define GATE263_TREE_215 3
#define GATE263_TREE_21WD 4
#define GATE263_TREE_20 5
/* B-003 older Java groups: 1.18–1.18.2 (btree18), 1.19–1.19.2 (btree192),
 * 1.19.3–1.19.4 (btree19), 1.20–1.20.6 (btree20 — the pre-1.21 tree; note
 * GATE263_TREE_20 above is the 1.21–1.21.3 tree generated from btree20 too but
 * kept under its original historical id). */
#define GATE263_TREE_18 6
#define GATE263_TREE_192 7
#define GATE263_TREE_194 8
#define GATE263_TREE_120 9
void gate263_set_tree_version(int version);
int gate263_tree_version(void);

/* World type selector (mirrors witchfinder::WorldGenType: 0 Default,
 * 1 LargeBiomes, 2 SingleSwamp, 3 Amplified), thread-local, default 0.
 * Independent of the tree version.  gate263_init() keeps the selected world
 * type (and passes the effective type to d263: 1 -> large, 3 -> amplified,
 * 0/2 -> default).  LargeBiomes samples the *_large climate noises;
 * SingleSwamp makes gate/precheck/bool_is_swamp always 1 and biome_at return
 * 6, while baseheight/start_y keep the default climate.  Amplified keeps the
 * default climate/RTree gate and default biome layout (no single bypass) while
 * baseheight/start_y/HPos use the amplified terrain (d263 world type 3). */
void gate263_set_world_type(int world_type);
int gate263_world_type(void);

/* d263_init(seed) + aq263_init(seed). */
void gate263_init(uint64_t seed);
uint64_t gate263_world_seed(void);

/* 26.3 Climate.Sampler.sample(qx,qy,qz) -> quantized TargetPoint (exact ints).
 * np order: temperature, humidity(vegetation), continentalness, erosion, depth, ridges. */
void gate263_climate(int qx, int qy, int qz, int64_t np[6]);

/* Exact 26.3 RTree lookup on those values: winner == swamp (cubiomes id 6). */
int gate263_bool_is_swamp(const int64_t np[6]);

/* Structure.couldValidBiomeExistInTerrainColumn at chunk-center quart x/z:
 * quartY from -17 to 80 inclusive. 1 = any swamp, 0 = none. */
int gate263_precheck(int qx, int qz);

/* Real SwampHutStructure gate: qy = floor(start_y/4), sample at (qx,qy,qz),
 * return 1 iff the exact 26.3 RTree winner is swamp. */
int gate263_gate(int start_y, int qx, int qz);

/* Block-coordinate conveniences (qx = floor(x/4), qz = floor(z/4)). */
int gate263_gate_at_block(int start_y, int block_x, int block_z);
int gate263_precheck_at_block(int block_x, int block_z);
int gate263_biome_at(int qx, int qy, int qz);  /* RTree winner id (diagnostic) */

/* Optional: getBaseHeight(WORLD_SURFACE_WG) via d263_final_col (column volume)
 * + aq263_begin_column/aq263_compute_substance.  Returns first non-air y + 1
 * (blockY in -64..319), or -64 if no non-air column (matches getBaseHeight).
 * start_y = gate263_start_y() = baseheight - 1. */
int gate263_baseheight(int block_x, int block_z);
int gate263_start_y(int block_x, int block_z);

/* Convenience names / ids. */
const char *gate263_biome_name(int biome_id);
int gate263_biome_is_swamp(int biome_id);

#ifdef __cplusplus
}
#endif

#endif /* GATE263_H */
