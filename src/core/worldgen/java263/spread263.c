/* 26.3 postProcessGeneration one-tick fluid flow model for y~62 swamp water heightmap.
 *
 * Sources = positions marked for post-processing (doFill aquifer.shouldScheduleFluidUpdate,
 * MaterialSystem water, carvers/topMaterial water).  Each marked water source gets one
 * FluidState.tick -> WaterFluid.spread -> FlowingFluid.getSpread():
 *   - if it can flow DOWN (below is air or non-source water) it flows down and spreads to
 *     the sides only when sourceNeighborCount >= 3;
 *   - otherwise (source, or not a water hole) it computes getSpread():
 *       candidates = horizontal neighbours that are air or non-source water;
 *       score = 0 for a "hole" (neighbour's block below is air/water), else recursive
 *               getSlopeDistance up to 4 (WaterFluid.getSlopeFindDistance = 4);
 *       spread to every candidate with the minimum score.
 * Only water presence matters for the heightmap; source/non-source tracking follows
 * getNewLiquid: a spread target becomes a source only with >= 2 adjacent source
 * neighbours AND canConvertToSource AND (solid below OR same-fluid source below).
 * (Without the below check a filled hole over air was wrongly promoted to source;
 * that broke the 2 default columns in 1824390,-784961 / 1824391,-784959.)
 */
#include "spread263.h"
#include "wf_tls.h"

#include <string.h>

static inline long sidx(int x, int y, int z) { return ((long)(z * 16 + x) * 384L) + (long)(y + 64); }

typedef struct {
    int cx, cz;
    uint8_t *state;
    uint8_t *wsrc; /* 1 = water source, 0 = flowing */
} sp_ctx;

static inline int st_at(const sp_ctx *c, int x, int y, int z) {
    if (x < 0 || x >= 16 || z < 0 || z >= 16 || y < -64 || y > 319) return 1; /* treat outside as solid for local model */
    return c->state[sidx(x, y, z)];
}
static inline int wsrc_at(const sp_ctx *c, int x, int y, int z) {
    if (x < 0 || x >= 16 || z < 0 || z >= 16 || y < -64 || y > 319) return 0;
    return c->wsrc[sidx(x, y, z)];
}

static int is_hole(const sp_ctx *c, int x, int y, int z) {
    /* isWaterHole: block at pos can hold water, below can hold water (air/water) */
    int cur = st_at(c, x, y, z);
    int below = st_at(c, x, y - 1, z);
    return cur != 1 && below != 1;
}

/* candidate passable for flow: non-solid and not a water source */
static int passable(const sp_ctx *c, int x, int y, int z) {
    int s = st_at(c, x, y, z);
    if (s == 1) return 0;
    if (s == 2 && wsrc_at(c, x, y, z)) return 0;
    return 1;
}

static const int DX[4] = {1, -1, 0, 0};
static const int DZ[4] = {0, 0, 1, -1};

/* FlowingFluid.getSlopeDistance for WaterFluid (getSlopeFindDistance=4) */
static int slope_distance(const sp_ctx *c, int x, int y, int z, int depth, int fromDir) {
    int best = 1000;
    for (int d = 0; d < 4; d++) {
        if (d == fromDir) continue;
        int nx = x + DX[d], nz = z + DZ[d];
        if (nx < 0 || nx >= 16 || nz < 0 || nz >= 16) continue;
        if (!passable(c, nx, y, nz)) continue;
        if (is_hole(c, nx, y, nz)) return depth;
        if (depth < 4) {
            int v = slope_distance(c, nx, y, nz, depth + 1, d ^ 1);
            if (v < best) best = v;
        }
    }
    return best;
}

static int source_neighbors(const sp_ctx *c, int x, int y, int z) {
    int n = 0;
    for (int d = 0; d < 4; d++) {
        int nx = x + DX[d], nz = z + DZ[d];
        if (nx < 0 || nx >= 16 || nz < 0 || nz >= 16) continue;
        if (st_at(c, nx, y, nz) == 2 && wsrc_at(c, nx, y, nz)) n++;
    }
    return n;
}

/* spreadToSides / getSpread for a water source at (x,y,z) */
static void spread_sides(sp_ctx *c, int x, int y, int z) {
    int best = 1000;
    int chosen[4] = {0, 0, 0, 0};
    for (int d = 0; d < 4; d++) {
        int nx = x + DX[d], nz = z + DZ[d];
        if (nx < 0 || nx >= 16 || nz < 0 || nz >= 16) continue;
        if (!passable(c, nx, y, nz)) continue;
        int dist;
        if (is_hole(c, nx, y, nz)) dist = 0;
        else dist = slope_distance(c, nx, y, nz, 1, d ^ 1);
        if (dist < best) { best = dist; memset(chosen, 0, sizeof(chosen)); }
        if (dist <= best) chosen[d] = 1;
    }
    for (int d = 0; d < 4; d++) {
        if (!chosen[d]) continue;
        int nx = x + DX[d], nz = z + DZ[d];
        if (nx < 0 || nx >= 16 || nz < 0 || nz >= 16) continue;
        int cur = c->state[sidx(nx, y, nz)];
        if (cur == 0) {
            long ni = sidx(nx, y, nz);
            c->state[ni] = 2;
            /* FlowingFluid.getNewLiquid (1.20.6 env.java:149-155, 26.3
             * FlowingFluid.java:180-186): water becomes a source only when
             * >=2 source neighbours AND canConvertToSource AND with solid
             * below or a source of the same fluid below.  The old port only
             * checked the neighbour count; a filled hole with AIR below was
             * wrongly promoted to source, so it stopped acting as a
             * slope-distance-0 hole and the original source spread elsewhere
             * (the 2 residual default columns in 1824390,-784961 /
             * 1824391,-784959). */
            int bel = st_at(c, nx, y - 1, nz);
            int bsrc = (bel == 2 && wsrc_at(c, nx, y - 1, nz));
            c->wsrc[ni] = (source_neighbors(c, nx, y, nz) >= 2 &&
                           (bel == 1 || bsrc)) ? 1 : 0;
        }
    }
}

#define SPREAD_Y_MIN 58
#define SPREAD_Y_MAX 63

void spread263_apply(int cx, int cz, uint8_t *state, uint8_t *wsrc, const uint8_t *mark) {
    sp_ctx c = { cx, cz, state, wsrc };
    /* Fluid.tick -> WaterFluid.spread for each marked water source (only near y=62 matters). */
    for (int y = SPREAD_Y_MAX; y >= SPREAD_Y_MIN; y--) {
        for (int z = 0; z < 16; z++) {
            for (int x = 0; x < 16; x++) {
                long idx = sidx(x, y, z);
                if (!mark[idx]) continue;
                if (state[idx] != 2) continue;
                int below = st_at(&c, x, y - 1, z);
                int canDown = (below == 0) || (below == 2 && !wsrc_at(&c, x, y - 1, z));
                if (canDown) {
                    /* falls down; spreads sideways only if enclosed by >=3 source neighbours */
                    if (source_neighbors(&c, x, y, z) >= 3) spread_sides(&c, x, y, z);
                    continue;
                }
                if (below == 2 && wsrc_at(&c, x, y - 1, z)) {
                    /* below is water source: canMaybePassThrough false -> falls through to source branch */
                }
                if (!wsrc_at(&c, x, y, z) && is_hole(&c, x, y, z)) continue;
                spread_sides(&c, x, y, z);
            }
        }
    }
}


/* ---------------- 3x3-region variant for cross-chunk postProcess fluid flow ---------------- */
static WF_J263_TLS uint8_t *R_ST = 0, *R_WS = 0; /* 9 * 98304: k=(gz>>4)*3+(gx>>4), local idx */

static inline int ridx(int gx, int y, int gz) {
    int k = (gz >> 4) * 3 + (gx >> 4);
    int lx = gx & 15, lz = gz & 15;
    return k * 98304 + (lz * 16 + lx) * 384 + (y + 64);
}
static inline int r_st(int gx, int y, int gz) {
    if (gx < 0 || gx >= 48 || gz < 0 || gz >= 48 || y < -64 || y > 319) return 1;
    return R_ST[ridx(gx, y, gz)];
}
static inline int r_ws(int gx, int y, int gz) {
    if (gx < 0 || gx >= 48 || gz < 0 || gz >= 48 || y < -64 || y > 319) return 0;
    return R_WS[ridx(gx, y, gz)];
}
static int r_hole(int gx, int y, int gz) { return r_st(gx, y, gz) != 1 && r_st(gx, y - 1, gz) != 1; }
static int r_passable(int gx, int y, int gz) {
    int s = r_st(gx, y, gz);
    if (s == 1) return 0;
    if (s == 2 && r_ws(gx, y, gz)) return 0;
    return 1;
}
static int r_slope(int gx, int y, int gz, int depth, int fromDir) {
    int best = 1000;
    for (int d = 0; d < 4; d++) {
        if (d == fromDir) continue;
        int nx = gx + DX[d], nz = gz + DZ[d];
        if (nx < 0 || nx >= 48 || nz < 0 || nz >= 48) continue;
        if (!r_passable(nx, y, nz)) continue;
        if (r_hole(nx, y, nz)) return depth;
        if (depth < 4) {
            int v = r_slope(nx, y, nz, depth + 1, d ^ 1);
            if (v < best) best = v;
        }
    }
    return best;
}
static int r_srcnbr(int gx, int y, int gz) {
    int n = 0;
    for (int d = 0; d < 4; d++) {
        int nx = gx + DX[d], nz = gz + DZ[d];
        if (nx < 0 || nx >= 48 || nz < 0 || nz >= 48) continue;
        if (r_st(nx, y, nz) == 2 && r_ws(nx, y, nz)) n++;
    }
    return n;
}
static void r_spread_sides(int gx, int y, int gz) {
    int best = 1000, chosen[4] = {0, 0, 0, 0};
    for (int d = 0; d < 4; d++) {
        int nx = gx + DX[d], nz = gz + DZ[d];
        if (nx < 0 || nx >= 48 || nz < 0 || nz >= 48) continue;
        if (!r_passable(nx, y, nz)) continue;
        int dist = r_hole(nx, y, nz) ? 0 : r_slope(nx, y, nz, 1, d ^ 1);
        if (dist < best) { best = dist; memset(chosen, 0, sizeof(chosen)); }
        if (dist <= best) chosen[d] = 1;
    }
    for (int d = 0; d < 4; d++) {
        if (!chosen[d]) continue;
        int nx = gx + DX[d], nz = gz + DZ[d];
        if (nx < 0 || nx >= 48 || nz < 0 || nz >= 48) continue;
        int idx = ridx(nx, y, nz);
        if (R_ST[idx] == 0) {
            R_ST[idx] = 2;
            /* same vanilla source-conversion condition as spread_sides() */
            int bel = r_st(nx, y - 1, nz);
            int bsrc = (bel == 2 && r_ws(nx, y - 1, nz));
            R_WS[idx] = (r_srcnbr(nx, y, nz) >= 2 &&
                         (bel == 1 || bsrc)) ? 1 : 0;
        }
    }
}

void spread263_apply_region(uint8_t *st9, uint8_t *ws9, const uint8_t *mk9) {
    R_ST = st9; R_WS = ws9;
    for (int k = 0; k < 9; k++) {
        for (int y = SPREAD_Y_MAX; y >= SPREAD_Y_MIN; y--) {
            for (int lz = 0; lz < 16; lz++) {
                for (int lx = 0; lx < 16; lx++) {
                    int idx = k * 98304 + (lz * 16 + lx) * 384 + (y + 64);
                    if (!mk9[idx]) continue;
                    if (st9[idx] != 2) continue;
                    int gx = (k % 3) * 16 + lx, gz = (k / 3) * 16 + lz;
                    int below = r_st(gx, y - 1, gz);
                    int canDown = (below == 0) || (below == 2 && !r_ws(gx, y - 1, gz));
                    if (canDown) {
                        if (r_srcnbr(gx, y, gz) >= 3) r_spread_sides(gx, y, gz);
                        continue;
                    }
                    if (!r_ws(gx, y, gz) && r_hole(gx, y, gz)) continue;
                    r_spread_sides(gx, y, gz);
                }
            }
        }
    }
    R_ST = 0; R_WS = 0;
}
