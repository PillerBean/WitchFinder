/* Legacy (1.19–26.2) double-precision final_density evaluator.
 *
 * Source: the project's archived legacy-double engine
 * (_archive_lowy_witch_hut_20261216/third_party/lowyswamphut/src), which was
 * validated against 26.1.2-era oracles.  We only need the old interpolated
 * final_density at a block cell to decide solid/air on float32 boundary cells:
 * the 26.3 float32 engine and the legacy double engine differ by <1e-6, but
 * at cliff boundaries (density == 0 or +/-2e-8) that flips the top block by 1.
 *
 * Amplified support was added for B-003: same legacy double noise stack, with
 * the overworld_amplified spline roots (terrain_table_amplified.h) and
 * slideOverworld(true) (top 304..320, bottom target 0.4).
 *
 * C11, no fast-math.  Only used inside the version-gated legacy fallback.
 */
#ifndef WITCHFINDER_LEGACY_DENSITY_H
#define WITCHFINDER_LEGACY_DENSITY_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct legacy_density_ctx legacy_density_ctx;

/* world_type mirrors WorldGenType: 0 default, 1 large_biomes, 2 single
 * (default terrain), 3 amplified. */
legacy_density_ctx *legacy_density_create(uint64_t seed, int world_type);
void legacy_density_destroy(legacy_density_ctx *c);

/* Interpolated final_density (the value Aquifer.computeSubstance receives) at
 * block coordinates, using the legacy double stack. */
double legacy_density_at(legacy_density_ctx *c, int bx, int by, int bz);

#ifdef __cplusplus
}
#endif

#endif
