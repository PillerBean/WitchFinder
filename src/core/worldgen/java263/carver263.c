#include <math.h>
#include "wf_tls.h"
#include <string.h>
#include <stdio.h>
#include "rng.h"
#include "sin_table.h"
#include "aquifer263.h"
#include "carver263.h"
#include "noise263.h"

WF_J263_TLS uint8_t *crv263_mark_out = 0;
WF_J263_TLS const uint8_t *crv263_biome_swamp = 0;

static inline int imax(int a, int b) { return a > b ? a : b; }
static inline int imin(int a, int b) { return a < b ? a : b; }
static inline int jfloor(double d) { return (int)floor(d); }

static WF_J263_TLS int g_crv_mth264 = 0;
void crv263_set_mth_264(int enabled) { g_crv_mth264 = enabled ? 1 : 0; }

/* 26.3 Mth.sin/cos: truncate(a*C); 26.4 changed to trunc(a*C + 0.5) for
 * a>=0 and -sin(|a|)/cos(|a|) for a<0 (javap-verified). */
float crv_mc_sin(double a) {
    if (!g_crv_mth264)
        return LYSH_MC_SIN[(int)((int64_t)(a * 10430.378350470453) & 65535LL)];
    int idx;
    if (a >= 0.0) {
        idx = (int)((int64_t)(a * 10430.378350470453 + 0.5) & 65535LL);
        return LYSH_MC_SIN[idx];
    }
    idx = (int)((int64_t)((-a) * 10430.378350470453 + 0.5) & 65535LL);
    return -LYSH_MC_SIN[idx];
}
float crv_mc_cos(double a) {
    if (!g_crv_mth264)
        return LYSH_MC_SIN[(int)((int64_t)(a * 10430.378350470453 + 16384.0) & 65535LL)];
    double v = (a >= 0.0 ? a : -a) * 10430.378350470453 + 16384.0 + 0.5;
    return LYSH_MC_SIN[(int)((int64_t)v & 65535LL)];
}

static inline float lcg_next_float(lysh_lcg *r) { return (float)lysh_lcg_next_bits(r, 24) * 5.9604645e-8f; }
static inline float uniform_float(lysh_lcg *r, float lo, float hi) { return lcg_next_float(r) * (hi - lo) + lo; }
static inline float trapezoid_float(lysh_lcg *r, float lo, float hi, float plateau) {
    float d = hi - lo;
    float e = (d - plateau) / 2.0f;
    float f = d - e;
    float a = lcg_next_float(r) * f + lo;
    return a + lcg_next_float(r) * e;
}
static inline int uniform_height(lysh_lcg *r, int lo, int hi) { return lysh_lcg_next_int_bound(r, hi - lo + 1) + lo; }

#define CARVE_MIN_Y (-64)
#define CARVE_GEN_DEPTH 384
#define CARVE_MASK_MIN_Y (-63)
#define CARVE_MASK_MAX_Y (312)
#define CARVE_HEIGHT (376)
#define CARVE_CAVE_BOUND 15
#define CARVE_I9 112
#define CARVE_CAVE_PROB 0.15f
#define CARVE_EXTRA_PROB 0.07f
#define CARVE_CANYON_PROB 0.01f
#define CARVE_CAVE_Y_LO (-56)
#define CARVE_CAVE_Y_HI (180)
#define CARVE_EXTRA_Y_HI (47)
#define CARVE_CANYON_Y_LO (10)
#define CARVE_CANYON_Y_HI (67)
#define CARVE_CANYON_Y_SCALE (3.0f)
#define CARVE_CANYON_SMOOTH 3
/* 26.3 canyon.json: vertical_radius_default_factor=1.0, vertical_radius_center_factor=0.0
 * (archive carver.c had these two swapped; 1.21.1 official data also 1.0/0.0). */
#define CARVE_CANYON_VR_DEFAULT (1.0f)
#define CARVE_CANYON_VR_CENTER  (0.0f)

typedef struct {
    int kind;                 /* 0 cave, 1 canyon */
    double floor_level;
    const float *width;
} carve_skip;

typedef struct {
    int tgt_min_x, tgt_min_z;
    double tgt_mid_x, tgt_mid_z;
    uint8_t *mask;            /* 256 * 376, index (y+63)*256 + z*16 + x */
} carve_ctx;

static inline void mask_set(carve_ctx *c, int lx, int y, int lz) {
    c->mask[(y - CARVE_MASK_MIN_Y) * 256 + (lz << 4) + lx] = 1;
}

static int skip_should_skip(const carve_skip *sk, double nx, double ny, double nz, int block_y) {
    if (sk->kind == 0) {
        if (ny <= sk->floor_level) return 1;
        return (nx * nx + ny * ny + nz * nz) >= 1.0;
    }
    {
        int idx = block_y - CARVE_MIN_Y - 1;
        return (nx * nx + nz * nz) * (double)sk->width[idx] + ny * ny / 6.0 >= 1.0;
    }
}

static void carve_ellipsoid(carve_ctx *c, const carve_skip *sk,
                            double x, double y, double z, double hr, double vr) {
    double reach = 16.0 + hr * 2.0;
    if (fabs(x - c->tgt_mid_x) > reach || fabs(z - c->tgt_mid_z) > reach) return;
    int min_bx = c->tgt_min_x, min_bz = c->tgt_min_z;
    int i = imax(jfloor(x - hr) - min_bx - 1, 0);
    int j = imin(jfloor(x + hr) - min_bx, 15);
    int k = imax(jfloor(y - vr) - 1, CARVE_MASK_MIN_Y);
    int m = imin(jfloor(y + vr) + 1, CARVE_MASK_MAX_Y);
    int n = imax(jfloor(z - hr) - min_bz - 1, 0);
    int o = imin(jfloor(z + hr) - min_bz, 15);
    for (int p = i; p <= j; p++) {
        int bx = min_bx + p;
        double nx = ((double)bx + 0.5 - x) / hr;
        for (int s = n; s <= o; s++) {
            int bz = min_bz + s;
            double nz = ((double)bz + 0.5 - z) / hr;
            if (nx * nx + nz * nz >= 1.0) continue;
            for (int v = m; v > k; v--) {
                double ny = ((double)v - 0.5 - y) / vr;
                if (skip_should_skip(sk, nx, ny, nz, v)) continue;
                mask_set(c, p, v, s);
            }
        }
    }
}

static float cave_get_thickness(lysh_lcg *r) {
    float f = lcg_next_float(r) * 2.0f + lcg_next_float(r);
    if (lysh_lcg_next_int_bound(r, 10) == 0) {
        float a = lcg_next_float(r);
        float b = lcg_next_float(r);
        f = f * (a * b * 3.0f + 1.0f);
    }
    return f;
}

static void cave_create_room(carve_ctx *c, const carve_skip *sk,
                             double x, double y, double z, float f1, double y_scale_cfg) {
    float sf = crv_mc_sin(1.5707963705062866);
    double d17 = 1.5 + (double)(sf * f1);
    double d19 = d17 * y_scale_cfg;
    carve_ellipsoid(c, sk, x + 1.0, y, z, d17, d19);
}

static void cave_create_tunnel(carve_ctx *c, const carve_skip *sk, uint64_t seed,
                               double x, double y, double z, double d4, double d5,
                               float thickness, float yaw, float pitch,
                               int first_step, int total_steps, double y_scale) {
    lysh_lcg r;
    lysh_lcg_set_seed(&r, seed);
    int branch_step = lysh_lcg_next_int_bound(&r, total_steps / 2) + total_steps / 4;
    int wide = (lysh_lcg_next_int_bound(&r, 6) == 0);
    float f30 = 0.0f, f31 = 0.0f;
    for (int i = first_step; i < total_steps; i++) {
        float ang = (float)i * 3.1415927f / (float)total_steps;
        double radius = 1.5 + (double)(crv_mc_sin((double)ang) * thickness);
        double vert_base = radius * y_scale;

        float cos_pitch = crv_mc_cos((double)pitch);
        x += (double)(crv_mc_cos((double)yaw) * cos_pitch);
        y += (double)crv_mc_sin((double)pitch);
        z += (double)(crv_mc_sin((double)yaw) * cos_pitch);

        pitch *= wide ? 0.92f : 0.7f;
        pitch += f31 * 0.1f;
        yaw += f30 * 0.1f;
        f31 *= 0.9f;
        f30 *= 0.75f;
        {
            float a1 = lcg_next_float(&r), b1 = lcg_next_float(&r), c1 = lcg_next_float(&r);
            f31 += (a1 - b1) * c1 * 2.0f;
            float a2 = lcg_next_float(&r), b2 = lcg_next_float(&r), c2 = lcg_next_float(&r);
            f30 += (a2 - b2) * c2 * 4.0f;
        }
        if (i == branch_step && thickness > 1.0f) {
            uint64_t s1 = lysh_lcg_next_long(&r);
            float t1 = lcg_next_float(&r) * 0.5f + 0.5f;
            cave_create_tunnel(c, sk, s1, x, y, z, d4, d5, t1, yaw - 1.5707964f, pitch / 3.0f, i, total_steps, 1.0);
            uint64_t s2 = lysh_lcg_next_long(&r);
            float t2 = lcg_next_float(&r) * 0.5f + 0.5f;
            cave_create_tunnel(c, sk, s2, x, y, z, d4, d5, t2, yaw + 1.5707964f, pitch / 3.0f, i, total_steps, 1.0);
            return;
        }
        if (lysh_lcg_next_int_bound(&r, 4) == 0) continue;
        {
            double dx = x - c->tgt_mid_x, dz = z - c->tgt_mid_z;
            double dy = (double)(total_steps - i);
            double rr = (double)(thickness + 2.0f + 16.0f);
            if (!(dx * dx + dz * dz - dy * dy <= rr * rr)) return;
        }
        carve_ellipsoid(c, sk, x, y, z, radius * d4, vert_base * d5);
    }
}

static void cave_carve(carve_ctx *c, lysh_lcg *r, int origin_cx, int origin_cz, int y_hi) {
    int count = lysh_lcg_next_int_bound(r,
                    lysh_lcg_next_int_bound(r,
                        lysh_lcg_next_int_bound(r, CARVE_CAVE_BOUND) + 1) + 1);
    for (int k = 0; k < count; k++) {
        int lx = lysh_lcg_next_int_bound(r, 16);
        double x = (double)(origin_cx * 16 + lx);
        int y = uniform_height(r, CARVE_CAVE_Y_LO, y_hi);
        int lz = lysh_lcg_next_int_bound(r, 16);
        double z = (double)(origin_cz * 16 + lz);
        double hrm = (double)uniform_float(r, 0.7f, 1.4f);
        double vrm = (double)uniform_float(r, 0.8f, 1.3f);
        /* 26.3 startVerticalRadiusMultiplier.sample() sits here; default ConstantFloat(1.0) -> no RNG. */
        double floor_level = (double)uniform_float(r, -1.0f, -0.4f);

        carve_skip sk;
        sk.kind = 0;
        sk.floor_level = floor_level;
        sk.width = NULL;

        int tunnels = 1;
        if (lysh_lcg_next_int_bound(r, 4) == 0) {
            double room_y_scale = (double)uniform_float(r, 0.1f, 0.9f);
            float f28 = 1.0f + lcg_next_float(r) * 6.0f;
            cave_create_room(c, &sk, x, (double)y, z, f28, room_y_scale);
            tunnels += lysh_lcg_next_int_bound(r, 4);
        }
        for (int t = 0; t < tunnels; t++) {
            float yaw = lcg_next_float(r) * 6.2831855f;
            float pitch = (lcg_next_float(r) - 0.5f) / 4.0f;
            float thick = cave_get_thickness(r);
            int steps = CARVE_I9 - lysh_lcg_next_int_bound(r, CARVE_I9 / 4);
            uint64_t seed = lysh_lcg_next_long(r);
            cave_create_tunnel(c, &sk, seed, x, (double)y, z, hrm, vrm, thick, yaw, pitch, 0, steps, 1.0);
        }
    }
}

static void canyon_init_width_factors(lysh_lcg *r, float *out) {
    float f = 1.0f;
    for (int i = 0; i < CARVE_GEN_DEPTH; i++) {
        if (i == 0 || lysh_lcg_next_int_bound(r, CARVE_CANYON_SMOOTH) == 0) {
            float a = lcg_next_float(r);
            float b = lcg_next_float(r);
            f = 1.0f + a * b;
        }
        out[i] = f * f;
    }
}

static double canyon_update_vertical_radius(lysh_lcg *r, double d1, float f1, float f2) {
    float f7 = 1.0f - fabsf(0.5f - f2 / f1) * 2.0f;
    float f8 = CARVE_CANYON_VR_DEFAULT + CARVE_CANYON_VR_CENTER * f7;
    double base = (double)f8 * d1;
    return base * (double)uniform_float(r, 0.75f, 1.0f);
}

static void canyon_do_carve(carve_ctx *c, uint64_t seed,
                            double x, double y, double z, float thickness,
                            float yaw, float pitch, int first_step, int total_steps, double y_scale) {
    lysh_lcg r;
    lysh_lcg_set_seed(&r, seed);
    float width[CARVE_GEN_DEPTH];
    canyon_init_width_factors(&r, width);
    float yaw_drift = 0.0f, pitch_drift = 0.0f;
    for (int i = first_step; i < total_steps; i++) {
        float ang = (float)i * 3.1415927f / (float)total_steps;
        double radius = 1.5 + (double)(crv_mc_sin((double)ang) * thickness);
        double vert_radius = radius * y_scale;
        radius *= (double)uniform_float(&r, 0.75f, 1.0f);
        vert_radius = canyon_update_vertical_radius(&r, vert_radius, (float)total_steps, (float)i);

        float cos_pitch = crv_mc_cos((double)pitch);
        float sin_pitch = crv_mc_sin((double)pitch);
        x += (double)(crv_mc_cos((double)yaw) * cos_pitch);
        y += (double)sin_pitch;
        z += (double)(crv_mc_sin((double)yaw) * cos_pitch);

        pitch *= 0.7f;
        pitch += pitch_drift * 0.05f;
        yaw += yaw_drift * 0.05f;
        pitch_drift *= 0.8f;
        yaw_drift *= 0.5f;
        {
            float a1 = lcg_next_float(&r), b1 = lcg_next_float(&r), c1 = lcg_next_float(&r);
            pitch_drift += (a1 - b1) * c1 * 2.0f;
            float a2 = lcg_next_float(&r), b2 = lcg_next_float(&r), c2 = lcg_next_float(&r);
            yaw_drift += (a2 - b2) * c2 * 4.0f;
        }
        if (lysh_lcg_next_int_bound(&r, 4) == 0) continue;
        {
            double dx = x - c->tgt_mid_x, dz = z - c->tgt_mid_z;
            double dy = (double)(total_steps - i);
            double rr = (double)(thickness + 2.0f + 16.0f);
            if (!(dx * dx + dz * dz - dy * dy <= rr * rr)) return;
        }
        carve_skip sk;
        sk.kind = 1;
        sk.floor_level = 0.0;
        sk.width = width;
        carve_ellipsoid(c, &sk, x, y, z, radius, vert_radius);
    }
}

static void canyon_carve(carve_ctx *c, lysh_lcg *r, int origin_cx, int origin_cz) {
    int lx = lysh_lcg_next_int_bound(r, 16);
    double x = (double)(origin_cx * 16 + lx);
    int y = uniform_height(r, CARVE_CANYON_Y_LO, CARVE_CANYON_Y_HI);
    int lz = lysh_lcg_next_int_bound(r, 16);
    double z = (double)(origin_cz * 16 + lz);
    float yaw = lcg_next_float(r) * 6.2831855f;
    float pitch = uniform_float(r, -0.125f, 0.125f);
    double y_scale = (double)CARVE_CANYON_Y_SCALE; /* ConstantFloat: no RNG */
    float thick = trapezoid_float(r, 0.0f, 6.0f, 2.0f);
    float dist = uniform_float(r, 0.75f, 1.0f);
    int steps = (int)((float)CARVE_I9 * dist);
    uint64_t seed = lysh_lcg_next_long(r);
    canyon_do_carve(c, seed, x, (double)y, z, thick, yaw, pitch, 0, steps, y_scale);
}

static void set_large_feature_seed(lysh_lcg *r, uint64_t seed, int chunk_x, int chunk_z) {
    lysh_lcg_set_seed(r, seed);
    uint64_t a = lysh_lcg_next_long(r);
    uint64_t b = lysh_lcg_next_long(r);
    uint64_t res = ((uint64_t)(int64_t)chunk_x * a) ^ ((uint64_t)(int64_t)chunk_z * b) ^ seed;
    lysh_lcg_set_seed(r, res);
}

WF_J263_TLS long crv263_dbg_mask_count=0, crv263_dbg_starts[3]={0,0,0}, crv263_dbg_writes=0;
WF_J263_TLS uint8_t *crv263_dbg_mask_ptr = 0;

void crv263_apply(int target_chunk_x, int target_chunk_z, uint64_t world_seed, uint8_t *state) {
    static WF_J263_TLS uint8_t mask[256 * CARVE_HEIGHT];
    crv263_dbg_mask_ptr = mask;
    memset(mask, 0, sizeof(mask));
    carve_ctx c;
    c.tgt_min_x = target_chunk_x * 16;
    c.tgt_min_z = target_chunk_z * 16;
    c.tgt_mid_x = (double)(c.tgt_min_x + 8);
    c.tgt_mid_z = (double)(c.tgt_min_z + 8);
    c.mask = mask;

    for (int dx = -8; dx <= 8; dx++) {
        for (int dz = -8; dz <= 8; dz++) {
            int ox = target_chunk_x + dx, oz = target_chunk_z + dz;
            for (int ci = 0; ci < 3; ci++) {
                float prob = (ci == 0) ? CARVE_CAVE_PROB : (ci == 1) ? CARVE_EXTRA_PROB : CARVE_CANYON_PROB;
                lysh_lcg r;
                set_large_feature_seed(&r, world_seed + (uint64_t)ci, ox, oz);
                float f = lcg_next_float(&r);
                if (!(f <= prob)) continue;
                crv263_dbg_starts[ci]++;
                if (ci == 1) cave_carve(&c, &r, ox, oz, CARVE_EXTRA_Y_HI);
                else if (ci == 0) cave_carve(&c, &r, ox, oz, CARVE_CAVE_Y_HI);
                else canyon_carve(&c, &r, ox, oz);
            }
        }
    }
    { long mc=0; for (long i=0;i<(long)sizeof(mask);i++) mc+=mask[i]; crv263_dbg_mask_count=mc; }
    crv263_dbg_writes=0;
    /* 26.3 applyCarvingMask (top-down per column): every set voxel !uncarvable(bedrock) ->
     * aquifer.computeSubstance(...,0.0); while hasGrass (a grass/mycelium block was carved
     * above) and the block below is dirt, surfaceSystem.topMaterial() is applied to the
     * helper block.  In swamp, topMaterial at blockY==62 returns WATER when surface_swamp>=0
     * (y_above(62) && !y_above(63)); at y<=61 it returns grass; at y>=63 no water.
     * Block materials are approximated from the pre-carve state: topmost solid block above
     * air is grass, the 4 solid blocks below it are dirt. (Only grass/dirt distinction is
     * needed for the swamp water rule / hasGrass; other biomes/rules are out of scope.) */
    {
        static WF_J263_TLS uint8_t isgrass[98304], isdirt[98304];
        memset(isgrass, 0, sizeof(isgrass));
        memset(isdirt, 0, sizeof(isdirt));
        for (int lx = 0; lx < 16; lx++) {
            for (int lz = 0; lz < 16; lz++) {
                int base = (lz * 16 + lx) * 384;
                int gy = -1;
                for (int y = 383; y >= 0; y--) if (state[base + y] == 1) { gy = y; break; }
                if (gy >= 0 && (gy == 383 || state[base + gy + 1] == 0)) {
                    isgrass[base + gy] = 1;
                    for (int k = 1; k <= 4; k++)
                        if (gy - k >= 0 && state[base + gy - k] == 1) isdirt[base + gy - k] = 1;
                }
            }
        }
        for (int lx = 0; lx < 16; lx++) {
            for (int lz = 0; lz < 16; lz++) {
                int bx = c.tgt_min_x + lx, bz = c.tgt_min_z + lz;
                /* CarvingMask.visit calls visitColumn per contiguous set run; hasGrass is
                 * local to the visitor, so reset it for each run. */
                int scan = CARVE_HEIGHT - 1;
                while (scan >= 0) {
                    while (scan >= 0 && !mask[scan * 256 + (lz << 4) + lx]) scan--;
                    if (scan < 0) break;
                    int topy = scan;
                    while (scan >= 0 && mask[scan * 256 + (lz << 4) + lx]) scan--;
                    int boty = scan + 1;
                    int hasGrass = 0;
                    for (int ly = topy; ly >= boty; ly--) {
                    int by = CARVE_MASK_MIN_Y + ly;
                    int idx = (lz * 16 + lx) * 384 + (by + 64);
                    if (isgrass[idx] && state[idx] == 1) hasGrass = 1;
                    int s = aq263_compute_substance(bx, by, bz, 0.0);
                    int sh = aq263_last_should_schedule();
                    if (s == AQ_SOLID) continue;
                    crv263_dbg_writes++;
                    state[idx] = (s == AQ_AIR) ? 0 : (s == AQ_WATER ? 2 : 3);
                    if (s == AQ_WATER && sh && crv263_mark_out) crv263_mark_out[idx] = 1;
                    if (hasGrass) {
                        int hy = by - 1;
                        int hidx = idx - 1;
                        if (hy >= CARVE_MASK_MIN_Y && state[hidx] == 1 && isdirt[hidx]) {
                            if (hy == 62) {
                                float sn = nz263_get("surface_swamp", (double)bx, 0.0, (double)bz);
                                int sw = crv263_biome_swamp ? crv263_biome_swamp[lx + lz * 16] : 1;
                                if (sw && sn >= 0.0f) {
                                    state[hidx] = 2;
                                    if (crv263_mark_out) crv263_mark_out[hidx] = 1;
                                }
                                isdirt[hidx] = 0;
                            } else if (hy <= 61) {
                                state[hidx] = 1; /* topMaterial grass_block: non-air, height unchanged */
                                isdirt[hidx] = 0;
                            }
                        }
                    }
                    }
                }
            }
        }
    }
}
