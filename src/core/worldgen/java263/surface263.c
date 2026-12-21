#include "surface263.h"
#include "wf_tls.h"
#include "noise263.h"

#include <string.h>

WF_J263_TLS long surface263_dbg_sources = 0, surface263_dbg_spread = 0;

/* state index of block (x, y, z) inside a 16x384x16 chunk state array */
static inline long sidx(int x, int y, int z) {
    return ((long)(z * 16 + x) * 384L) + (long)(y + 64);
}

static WF_J263_TLS uint8_t g_src[256];

/* Step 1 (runs at SURFACE time, BEFORE carvers in 26.3 order):
 * material rule: swamp top solid at y=62 with surface_swamp >= 0 -> WATER.
 * Swamp rule requires on_floor: block at y=62 solid and y=63 air
 * (stoneDepthAbove <= 1); y_above(62) && !y_above(63) pins blockY == 62. */
void surface263_material_swamp(int chunk_x, int chunk_z, uint8_t *state,
                               const uint8_t *biome_is_swamp_256) {
    memset(g_src, 0, sizeof(g_src));
    surface263_dbg_sources = 0;
    for (int z = 0; z < 16; z++) {
        for (int x = 0; x < 16; x++) {
            int i = x + z * 16;
            if (biome_is_swamp_256 && !biome_is_swamp_256[i]) continue;
            long p62 = sidx(x, 62, z);
            if (state[p62] != 1) continue;       /* old block must be non-air non-fluid (stone) */
            if (state[p62 + 1] != 0) continue;   /* block above (63) must be air -> on_floor */
            float sn = nz263_get("surface_swamp", (double)(chunk_x * 16 + x), 0.0,
                                 (double)(chunk_z * 16 + z));
            if (sn >= 0.0f) {
                state[p62] = 2;                  /* WATER */
                g_src[i] = 1;
                surface263_dbg_sources++;
            }
        }
    }
}

/* Step 2 (runs at FULL time as LevelChunk.postProcessGeneration, after carvers):
 * one fluid tick per marked water source: horizontal flow to the four 4-neighbours
 * at y=62 when they are AIR. Newly placed water is only scheduled, not ticked again
 * in a tick-frozen world. Sources overwritten by carvers are skipped. */
void surface263_spread_swamp(uint8_t *state) {
    surface263_dbg_spread = 0;
    for (int z = 0; z < 16; z++) {
        for (int x = 0; x < 16; x++) {
            if (!g_src[x + z * 16]) continue;
            if (state[sidx(x, 62, z)] != 2) continue;  /* carver may have removed the source */
            static const int DX[4] = {1, -1, 0, 0};
            static const int DZ[4] = {0, 0, 1, -1};
            for (int k = 0; k < 4; k++) {
                int nx = x + DX[k], nz = z + DZ[k];
                if (nx < 0 || nx >= 16 || nz < 0 || nz >= 16) continue;
                long np = sidx(nx, 62, nz);
                if (state[np] == 0) {
                    state[np] = 2;               /* flowing WATER (level 1) */
                    surface263_dbg_spread++;
                }
            }
        }
    }
}

void surface263_apply_swamp(int chunk_x, int chunk_z, uint8_t *state,
                            const uint8_t *biome_is_swamp_256) {
    surface263_material_swamp(chunk_x, chunk_z, state, biome_is_swamp_256);
    surface263_spread_swamp(state);
}
