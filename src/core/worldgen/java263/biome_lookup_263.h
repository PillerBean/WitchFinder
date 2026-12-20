/* Minecraft 26.3 overworld multi-noise biome lookup (lookup layer only).
 *
 * Exposes the exact 26.3 Climate.RTree (19-ary, 8018 nodes) as a stateless
 * six-dimensional walk.  This is NOT the cubiomes 6-ary btree263 approximation:
 * leaf contents are the same, but ties are resolved like vanilla 26.3.
 *
 * Target quantization expected by the caller:
 *   np[i] = (long long)(float_value * 10000.0f)   (Java float multiply, then C cast)
 *   np[0] = temperature, np[1] = humidity (vegetation), np[2] = continentalness,
 *   np[3] = erosion,     np[4] = depth,                 np[5] = weirdness (ridges)
 *
 * Returned ids are cubiomes BiomeID values (see biomes.h; swamp=6,
 * dappled_forest=188).  No state is kept: a fresh search with lastResult=null
 * is performed (26.3's ThreadLocal lastResult did not change results in our
 * 100k-target simulation, see ../REPORT.md).
 */
#ifndef BIOME_LOOKUP_263_H
#define BIOME_LOOKUP_263_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BIOME263_BIOME_SWAMP 6
#define BIOME263_BIOME_DAPPLED_FOREST 188

/* Six quantized parameters, signed (values in practice -12000..11000). */
int biome263_lookup(const int64_t np[6]);

/* Same, for cubiomes-style uint64_t np[6] (e.g. lysh_biome / climateToBiome). */
int biome263_lookup_u64(const uint64_t np[6]);

/* "swamp", "dappled_forest", ... ; "unknown" for ids not used by 26.3 overworld. */
const char *biome263_biome_name(int biome_id);

/* Convenience: biome263_lookup(np) == BIOME263_BIOME_SWAMP. */
int biome263_is_swamp(int biome_id);

/* ------------------------------------------------------------------------- */
/* Introspection / self-check.                                               */
/* ------------------------------------------------------------------------- */
int biome263_tree_order(void);        /* 19 */
int biome263_tree_node_count(void);   /* 8018 */
int biome263_tree_leaf_count(void);   /* 7594 */
int biome263_tree_param_count(void);  /* 103 */
int biome263_tree_steps(int depth);   /* steps[depth], or -1 if out of range */

/* Walk the whole tree; 0 means: all nodes reachable exactly once, all param
 * indices / child indices in range, leaf count and node count match, steps are
 * the expected 26.3 shape {7240,381,20,1,0}.  Returns number of problems. */
int biome263_validate_tree(void);

#ifdef __cplusplus
}
#endif

#endif /* BIOME_LOOKUP_263_H */
