/* Minecraft 26.2 overworld multi-noise biome lookup (lookup layer only).
 *
 * Exposes the exact 26.2 Climate.RTree (6-ary, 9113 nodes, 7594 leaves,
 * childrenPerNode=6) as a stateless six-dimensional walk.  This is the real
 * tree dumped from client-26.2.jar; cubiomes btree262.h is stale (7557 leaves)
 * and is NOT query-identical.
 *
 * Target quantization expected by the caller:
 *   np[i] = (long long)(float_value * 10000.0f)   (Java float multiply, then C cast)
 *   np[0] = temperature, np[1] = humidity (vegetation), np[2] = continentalness,
 *   np[3] = erosion,     np[4] = depth,                 np[5] = weirdness (ridges)
 *
 * Returned ids are cubiomes BiomeID values (see biomes.h; swamp=6,
 * dappled_forest=188 is not present in 26.2).  No state is kept: a fresh
 * search is performed.
 */
#ifndef BIOME_LOOKUP_262_H
#define BIOME_LOOKUP_262_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BIOME262_BIOME_SWAMP 6

/* Six quantized parameters, signed (values in practice -12000..11000). */
int biome262_lookup(const int64_t np[6]);

/* Same, for cubiomes-style uint64_t np[6] (e.g. lysh_biome / climateToBiome). */
int biome262_lookup_u64(const uint64_t np[6]);

/* "swamp", "dappled_forest", ... ; "unknown" for ids not used by 26.2 overworld. */
const char *biome262_biome_name(int biome_id);

/* Convenience: biome262_lookup(np) == BIOME262_BIOME_SWAMP. */
int biome262_is_swamp(int biome_id);

/* ------------------------------------------------------------------------- */
/* Introspection / self-check.                                               */
/* ------------------------------------------------------------------------- */
int biome262_tree_order(void);        /* 19 */
int biome262_tree_node_count(void);   /* 8018 */
int biome262_tree_leaf_count(void);   /* 7594 */
int biome262_tree_param_count(void);  /* 103 */
int biome262_tree_steps(int depth);   /* steps[depth], or -1 if out of range */

/* Walk the whole tree; 0 means: all nodes reachable exactly once, all param
 * indices / child indices in range, leaf count and node count match, steps are
 * the expected 26.2 shape {7240,381,20,1,0}.  Returns number of problems. */
int biome262_validate_tree(void);

#ifdef __cplusplus
}
#endif

#endif /* BIOME_LOOKUP_262_H */
