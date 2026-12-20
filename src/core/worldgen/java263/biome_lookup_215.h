/* Minecraft 1.21.x overworld multi-noise biome lookup (lookup layer only).
 *
 * Exposes the exact 1.21.x Climate.RTree (6-ary, 9112 nodes) as a stateless
 * six-dimensional walk.  This is NOT the cubiomes 6-ary btree263 approximation:
 * leaf contents are the same, but ties are resolved like vanilla 1.21.x.
 *
 * Target quantization expected by the caller:
 *   np[i] = (long long)(float_value * 10000.0f)   (Java float multiply, then C cast)
 *   np[0] = temperature, np[1] = humidity (vegetation), np[2] = continentalness,
 *   np[3] = erosion,     np[4] = depth,                 np[5] = weirdness (ridges)
 *
 * Returned ids are cubiomes BiomeID values (see biomes.h; swamp=6,
 * dappled_forest=188).  No state is kept: a fresh search with lastResult=null
 * is performed (1.21.x's ThreadLocal lastResult did not change results in our
 * 100k-target simulation, see ../REPORT.md).
 */
#ifndef BIOME_LOOKUP_215_H
#define BIOME_LOOKUP_215_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BIOME215_BIOME_SWAMP 6
#define BIOME215_BIOME_DAPPLED_FOREST 188

/* Six quantized parameters, signed (values in practice -12000..11000). */
int biome215_lookup(const int64_t np[6]);

/* Same, for cubiomes-style uint64_t np[6] (e.g. lysh_biome / climateToBiome). */
int biome215_lookup_u64(const uint64_t np[6]);

/* "swamp", "dappled_forest", ... ; "unknown" for ids not used by 1.21.x overworld. */
const char *biome215_biome_name(int biome_id);

/* Convenience: biome215_lookup(np) == BIOME215_BIOME_SWAMP. */
int biome215_is_swamp(int biome_id);

/* ------------------------------------------------------------------------- */
/* Introspection / self-check.                                               */
/* ------------------------------------------------------------------------- */
int biome215_tree_order(void);        /* 6 */
int biome215_tree_node_count(void);   /* 9112 */
int biome215_tree_leaf_count(void);   /* 7593 */
int biome215_tree_param_count(void);  /* 139 */
int biome215_tree_steps(int depth);   /* steps[depth], or -1 if out of range */

/* Walk the whole tree; 0 means: all nodes reachable exactly once, all param
 * indices / child indices in range, leaf count and node count match, steps are
 * the expected 1.21.x shape {7240,381,20,1,0}.  Returns number of problems. */
int biome215_validate_tree(void);

#ifdef __cplusplus
}
#endif

#endif /* BIOME_LOOKUP_215_H */
