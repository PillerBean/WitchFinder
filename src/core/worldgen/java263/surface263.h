#ifndef SURFACE263_H
#define SURFACE263_H
#include <stdint.h>
#include "wf_tls.h"

/* Post-carver material / fluid-postprocess effects needed for the heightmap.
 *
 * In 26.3 the overworld `surface.json` material rule turns the solid top block at
 * y=62 of a swamp column into WATER when the 2D `minecraft:surface_swamp` noise is >= 0
 * (conditions: on_floor, y_above(62), not y_above(63), noise_threshold min 0.0).
 * MaterialSystem.setBlock marks that water for post-processing.  When the chunk becomes
 * FULL, LevelChunk.postProcessGeneration() runs one fluid tick per marked water block;
 * in a flat swamp this spreads water to the four horizontal neighbours at y=62 that are
 * AIR (newly placed flowing water is only scheduled, so it is not ticked again when the
 * world is ticked-frozen).
 *
 * state: 16*256*16... index=(z*16+x)*384+(y+64), 0=air,1=solid,2=water,3=lava.
 * biome_is_swamp: optional 256-entry mask indexed x+z*16 (NULL = all columns swamp).
 */
void surface263_apply_swamp(int chunk_x, int chunk_z, uint8_t *state,
                            const uint8_t *biome_is_swamp_256);
/* 26.3 order: material_swamp runs with buildSurface (before carvers),
 * spread_swamp runs at FULL (postProcessGeneration fluid tick, after carvers). */
void surface263_material_swamp(int chunk_x, int chunk_z, uint8_t *state,
                               const uint8_t *biome_is_swamp_256);
void surface263_spread_swamp(uint8_t *state);
extern WF_J263_TLS long surface263_dbg_sources, surface263_dbg_spread;
#endif
