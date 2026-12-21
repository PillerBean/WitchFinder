/* 26.3 Aquifer (NoiseBasedAquifer) port, float32 / double mix as in 26.3.
 * Algorithm is the same as 26.1.2 archive aquifer.c; differences:
 *  - surfaceLevel is a DensityFunction (PSL) with a cache filled by the ctor's
 *    maxSurfaceLevel() using sampleVolume (PSL vol-mode); cache hits return those values.
 *  - exclusion = min(-0.225F - erosion, max(depth - 0.9F, 0.0F)) as a DensityFunction.
 *  - volume may be 16x384x16 (chunk) or 1x384x1 (column).
 */
#include "aquifer263.h"
#include "wf_tls.h"
#include "density263.h"
#include "noise263.h"
#include "rng.h"

#include <math.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdio.h>

#define WAY_BELOW_MIN_Y (-32512)
#define FLOWING_UPDATE_SIMULARITY (-0.76) /* similarity(100,144) */

typedef struct { int level; int type; } FStat; /* type: AQ_AIR/AQ_WATER/AQ_LAVA */

static inline int fstat_at(FStat s, int y) { return y < s.level ? s.type : AQ_AIR; }
static inline int aq_equ(FStat a, FStat b) { return a.level == b.level && a.type == b.type; }

static int fdiv(int a, int b) { int q = a / b, r = a % b; if (r != 0 && ((r < 0) != (b < 0))) q--; return q; }
static inline int gx_of(int v) { return fdiv(v, 16); }
static inline int gy_of(int v) { return fdiv(v, 12); }
static inline int gz_of(int v) { return fdiv(v, 16); }
static inline int from_gx(int g, int o) { return g * 16 + o; }
static inline int from_gy(int g, int o) { return g * 12 + o; }
static inline int from_gz(int g, int o) { return g * 16 + o; }

/* ---------------- surface level cache ---------------- */
#define SC_N 2048
static WF_J263_TLS int64_t sc_key[SC_N];
static WF_J263_TLS int sc_val[SC_N];
static WF_J263_TLS int sc_n = 0;

static void sc_clear(void) { sc_n = 0; }
static int sc_get(int qx, int qz, int *out) {
    int64_t k = ((int64_t)qx << 32) ^ (uint32_t)qz;
    for (int i = 0; i < sc_n; i++) if (sc_key[i] == k) { *out = sc_val[i]; return 1; }
    return 0;
}
static void sc_put(int qx, int qz, int v) {
    int64_t k = ((int64_t)qx << 32) ^ (uint32_t)qz;
    for (int i = 0; i < sc_n; i++) if (sc_key[i] == k) { sc_val[i] = v; return; }
    if (sc_n < SC_N) { sc_key[sc_n] = k; sc_val[sc_n] = v; sc_n++; }
}

static int aq_surface_level_impl(int bx, int bz) {
    int qx = bx & ~3, qz = bz & ~3;
    int v;
    if (sc_get(qx, qz, &v)) return v;
    v = (int)floorf(d263_psl_get(qx, qz));
    sc_put(qx, qz, v);
    return v;
}

/* ---------------- grid state ---------------- */
static WF_J263_TLS int g_min_gx, g_min_gy, g_min_gz, g_sx, g_sy, g_sz, g_n;
static WF_J263_TLS int32_t g_level[512];
static WF_J263_TLS int8_t g_type[512];
static WF_J263_TLS uint8_t g_valid[512];
static WF_J263_TLS int64_t g_loc[512];
static WF_J263_TLS uint64_t g_rand_lo, g_rand_hi;
static WF_J263_TLS int g_skip;
static WF_J263_TLS int g_should_schedule;
static WF_J263_TLS int g_trace = 0;
void aq263_set_trace(int on){g_trace=on;}

static inline int aq_index(int gx, int gy, int gz) {
    int x = gx - g_min_gx, y = gy - g_min_gy, z = gz - g_min_gz;
    if (x < 0 || x >= g_sx || y < 0 || y >= g_sy || z < 0 || z >= g_sz) return -1;
    return (y * g_sz + z) * g_sx + x;
}

static FStat global_fluid(int y) {
    FStat s;
    if (y < -54) { s.level = -54; s.type = AQ_LAVA; }
    else { s.level = 63; s.type = AQ_WATER; }
    return s;
}

/* OverworldBiomeBuilder.deepDarkRegion(erosion, depth) > 0 */
static float exclusion263(int bx, int by, int bz) {
    float e = d263_erosion_get(bx, by, bz);
    float d = d263_depth_get(bx, by, bz);
    float a = -0.225f - e;
    float b = d - 0.9f;
    if (b < 0.0f) b = 0.0f;
    return a < b ? a : b;
}

static double clamped_map_d(double v, double fmin, double fmax, double tmin, double tmax) {
    double t = (v - fmin) / (fmax - fmin);
    if (t < 0.0) t = 0.0; else if (t > 1.0) t = 1.0;
    return tmin + t * (tmax - tmin);
}
static double map_d(double v, double fmin, double fmax, double tmin, double tmax) {
    double t = (v - fmin) / (fmax - fmin);
    return tmin + t * (tmax - tmin);
}

static int compute_randomized_fluid_surface_level(int x, int y, int z, int lowest) {
    int fx = fdiv(x, 16), fy = fdiv(y, 40), fz = fdiv(z, 16);
    int mid = fy * 40 + 20;
    float nv = nz263_get("aquifer_fluid_level_spread", (double)fx, (double)fy * 0.7142857142857143, (double)fz);
    double spread = (double)(nv * 10.0f); /* 26.3: sampleValue(float) * 10.0F (float mul) then widen */
    int q = (int)floor(spread / 3.0) * 3;
    int target = mid + q;
    return lowest < target ? lowest : target;
}

static int compute_surface_level(int x, int y, int z, FStat gf, int lowest, int centerUnder) {
    double partial, full;
    if (exclusion263(x, y, z) > 0.0f) {
        partial = -1.0; full = -1.0;
    } else {
        int dist = (lowest + 8) - y;
        double factor = centerUnder ? clamped_map_d((double)dist, 0.0, 64.0, 1.0, 0.0) : 0.0;
        double fn = (double)nz263_get("aquifer_fluid_level_floodedness", (double)x, (double)y * 0.67, (double)z);
        if (fn < -1.0) fn = -1.0; else if (fn > 1.0) fn = 1.0;
        double fthr = map_d(factor, 1.0, 0.0, -0.3, 0.8);
        double pthr = map_d(factor, 1.0, 0.0, -0.8, 0.4);
        partial = fn - pthr;
        full = fn - fthr;
    }
    if (full > 0.0) return gf.level;
    if (partial > 0.0) return compute_randomized_fluid_surface_level(x, y, z, lowest);
    return WAY_BELOW_MIN_Y;
}

static FStat compute_fluid(int x, int y, int z) {
    FStat gf = global_fluid(y);
    int lowest = INT32_MAX;
    int top = y + 12, bottom = y - 12;
    int centerUnder = 0;
    static const int OFF[13][2] = {
        {0,0},{-2,-1},{-1,-1},{0,-1},{1,-1},{-3,0},{-2,0},{-1,0},{1,0},{-2,1},{-1,1},{0,1},{1,1}
    };
    for (int i = 0; i < 13; i++) {
        int sx = x + 16 * OFF[i][0], sz = z + 16 * OFF[i][1];
        int psl = aq_surface_level_impl(sx, sz);
        int adj = psl + 8;
        int start = (OFF[i][0] == 0 && OFF[i][1] == 0);
        if (start && bottom > adj) return gf;
        int topAbove = top > adj;
        if (topAbove || start) {
            FStat gfs = global_fluid(adj);
            if (fstat_at(gfs, adj) != AQ_AIR) {
                if (start) centerUnder = 1;
                if (topAbove) return gfs;
            }
        }
        if (psl < lowest) lowest = psl;
    }
    FStat r;
    r.level = compute_surface_level(x, y, z, gf, lowest, centerUnder);
    r.type = gf.type;
    if (r.level <= -10 && r.level != WAY_BELOW_MIN_Y && r.type != AQ_LAVA) {
        int cx = fdiv(x, 64), cy = fdiv(y, 40), cz = fdiv(z, 64);
        float lv = nz263_get("aquifer_lava", (double)cx, (double)cy, (double)cz);
        if (fabsf(lv) > 0.3f) r.type = AQ_LAVA;
    }
    return r;
}

static int get_status(int idx) {
    if (g_valid[idx]) {
        FStat r = { g_level[idx], g_type[idx] };
        return idx;
    }
    int64_t p = g_loc[idx];
    int x = (int)(p >> 38);
    int y = (int)((p << 52) >> 52);
    int z = (int)((p << 26) >> 38);
    FStat r = compute_fluid(x, y, z);
    g_level[idx] = r.level;
    g_type[idx] = (int8_t)r.type;
    g_valid[idx] = 1;
    return idx;
}
static inline FStat status_of(int idx) {
    FStat r = { g_level[idx], g_type[idx] };
    return r;
}

static double similarity(int a, int b) { return 1.0 - (double)(b - a) / 25.0; }

static double calculate_pressure(int x, int y, int z, double *barrier_acc, FStat s1, FStat s2) {
    int t1 = fstat_at(s1, y), t2 = fstat_at(s2, y);
    if ((t1 == AQ_LAVA && t2 == AQ_WATER) || (t1 == AQ_WATER && t2 == AQ_LAVA)) return 2.0;
    int diff = s1.level - s2.level;
    if (diff < 0) diff = -diff;
    if (diff == 0) return 0.0;
    double avg = 0.5 * ((double)s1.level + (double)s2.level);
    double far = (double)y + 0.5 - avg;
    double base = (double)diff / 2.0;
    double bottomBias = 3.0;
    double d = base - fabs(far);
    double gradient;
    if (far > 0.0) {
        double c = 0.0 + d;
        gradient = c > 0.0 ? c / 1.5 : c / 2.5;
    } else {
        double c = bottomBias + d;
        gradient = c > 0.0 ? c / 3.0 : c / 10.0;
    }
    double noise;
    if (gradient < -2.0 || gradient > 2.0) noise = 0.0;
    else if (*barrier_acc != *barrier_acc) {
        noise = (double)nz263_get("aquifer_barrier", (double)x, (double)y * 0.5, (double)z);
        *barrier_acc = noise;
    } else noise = *barrier_acc;
    return 2.0 * (noise + gradient);
}

void aq263_init(uint64_t seed) {
    /* RandomState.random = Xoroshiro(seed).forkPositional(); then getOrCreateRandomFactory("aquifer") */
    uint64_t flo, fhi;
    nz263_get_root_factory(&flo, &fhi);
    xoroshiro_t fac = { flo, fhi };
    xoroshiro_t r;
    lysh_xr_create_random(&r, &fac, "minecraft:aquifer");
    g_rand_lo = lysh_xr_next_long(&r);
    g_rand_hi = lysh_xr_next_long(&r);
}

static void begin_volume(int minBX, int maxBX, int minBZ, int maxBZ) {
    sc_clear();
    g_min_gx = gx_of(minBX - 5);
    int max_gx = gx_of(maxBX - 5) + 1;
    g_sx = max_gx - g_min_gx + 1;
    g_min_gz = gz_of(minBZ - 5);
    int max_gz = gz_of(maxBZ - 5) + 1;
    g_sz = max_gz - g_min_gz + 1;
    g_min_gy = gy_of(-64 + 1) - 1;
    int max_gy = gy_of(319 + 1) + 1;
    g_sy = max_gy - g_min_gy + 1;
    g_n = g_sx * g_sy * g_sz;
    for (int i = 0; i < g_n; i++) { g_valid[i] = 0; g_loc[i] = INT64_MAX; }

    int x1 = from_gx(g_min_gx, 0), z1 = from_gz(g_min_gz, 0);
    int x2 = from_gx(max_gx, 9), z2 = from_gz(max_gz, 9);
    int minQx = fdiv(x1, 4), maxQx = fdiv(x2, 4);
    int minQz = fdiv(z1, 4), maxQz = fdiv(z2, 4);
    int maxPsl = INT32_MIN;
    for (int qz = minQz; qz <= maxQz; qz++) {
        for (int qx = minQx; qx <= maxQx; qx++) {
            int bx = qx * 4, bz = qz * 4;
            int v = (int)floorf(d263_psl_vol(bx, bz));
            sc_put(bx, bz, v);
            if (v > maxPsl) maxPsl = v;
        }
    }
    int maxAdj = maxPsl + 8;
    int gg = gy_of(maxAdj + 12) + 1;
    g_skip = from_gy(gg, 11) - 1;
}

void aq263_begin_chunk(int cx, int cz) {
    begin_volume(cx * 16, cx * 16 + 15, cz * 16, cz * 16 + 15);
}
void aq263_begin_column(int bx, int bz) {
    begin_volume(bx, bx, bz, bz);
}
int aq263_skip_sampling_above_y(void) { return g_skip; }
int aq263_last_should_schedule(void) { return g_should_schedule; }

void aq263_dbg(int x, int y, int z) {
    FStat gf = global_fluid(y);
    int lowest = INT32_MAX, top = y + 12, bottom = y - 12, centerUnder = 0;
    static const int OFF[13][2] = {
        {0,0},{-2,-1},{-1,-1},{0,-1},{1,-1},{-3,0},{-2,0},{-1,0},{1,0},{-2,1},{-1,1},{0,1},{1,1}
    };
    printf("AQDBG (%d,%d,%d) skip=%d gf=(%d,%d)\n", x,y,z,g_skip,gf.level,gf.type);
    for (int i = 0; i < 13; i++) {
        int sx=x+16*OFF[i][0], sz=z+16*OFF[i][1];
        int psl=aq_surface_level_impl(sx,sz), adj=psl+8, start=(OFF[i][0]==0&&OFF[i][1]==0);
        printf("  off(%d,%d) q=(%d,%d) psl=%d adj=%d%s",OFF[i][0],OFF[i][1],sx&~3,sz&~3,psl,adj,start?" START":"");
        if(start&&bottom>adj){printf(" -> early gf\n"); break;}
        int topAbove=top>adj;
        if(topAbove||start){FStat gfs=global_fluid(adj); int at=fstat_at(gfs,adj); printf(" under=%d",at!=AQ_AIR); if(at!=AQ_AIR){if(start)centerUnder=1; if(topAbove){printf(" -> early gfs\n"); break;}}}
        printf("\n");
        if(psl<lowest) lowest=psl;
    }
    int dist=(lowest+8)-y;
    double factor=centerUnder?clamped_map_d((double)dist,0.0,64.0,1.0,0.0):0.0;
    double fn=(double)nz263_get("aquifer_fluid_level_floodedness",(double)x,(double)y*0.67,(double)z);
    double fthr=map_d(factor,1.0,0.0,-0.3,0.8), pthr=map_d(factor,1.0,0.0,-0.8,0.4);
    float excl=exclusion263(x,y,z);
    printf("  lowest=%d dist=%d centerUnder=%d factor=%.9g fn=%.9g fthr=%.9g pthr=%.9g excl=%.9g\n",lowest,dist,centerUnder,factor,fn,fthr,pthr,excl);
    FStat r=compute_fluid(x,y,z);
    printf("  => fluid level=%d type=%d\n",r.level,r.type);
}
int aq263_surface_level(int bx, int bz) { return aq_surface_level_impl(bx, bz); }

/* Generate the random anchor for a grid cell. */
static inline int64_t anchor_location(int gx, int gy, int gz, int *isNew) {
    xoroshiro_t fac = { g_rand_lo, g_rand_hi };
    xoroshiro_t r;
    lysh_xr_create_random_pos(&r, &fac, gx, gy, gz);
    int ox = lysh_xr_next_int_bound(&r, 10);
    int oy = lysh_xr_next_int_bound(&r, 9);
    int oz = lysh_xr_next_int_bound(&r, 10);
    int x = from_gx(gx, ox), y = from_gy(gy, oy), z = from_gz(gz, oz);
    *isNew = 1;
    return ((int64_t)(x & 0x3FFFFFF) << 38) | ((int64_t)(z & 0x3FFFFFF) << 12) | (int64_t)(y & 0xFFF);
}

int aq263_compute_substance(int bx, int by, int bz, double density) {
    if (density > 0.0) { g_should_schedule = 0; return AQ_SOLID; }
    FStat gf = global_fluid(by);
    if (by > g_skip) { g_should_schedule = 0; return fstat_at(gf, by); }
    else if (fstat_at(gf, by) == AQ_LAVA) { g_should_schedule = 0; return AQ_LAVA; }

    int xa = gx_of(bx - 5), ya = gy_of(by + 1), za = gz_of(bz - 5);
    int d0 = INT32_MAX, d1 = INT32_MAX, d2 = INT32_MAX, d3 = INT32_MAX;
    int i0 = 0, i1 = 0, i2 = 0, i3 = 0;
    for (int x1 = 0; x1 <= 1; x1++) {
        for (int y1 = -1; y1 <= 1; y1++) {
            for (int z1 = 0; z1 <= 1; z1++) {
                int ggx = xa + x1, ggy = ya + y1, ggz = za + z1;
                int idx = aq_index(ggx, ggy, ggz);
                if (idx < 0) continue;
                int64_t loc = g_loc[idx];
                if (loc == INT64_MAX) {
                    int nw;
                    loc = anchor_location(ggx, ggy, ggz, &nw);
                    g_loc[idx] = loc;
                }
                int px = (int)(loc >> 38);
                int py = (int)((loc << 52) >> 52);
                int pz = (int)((loc << 26) >> 38);
                int dx = px - bx, dy = py - by, dz = pz - bz;
                int dist = dx * dx + dy * dy + dz * dz;
                if (dist <= d0) {
                    d3 = d2; d2 = d1; d1 = d0; d0 = dist;
                    i3 = i2; i2 = i1; i1 = i0; i0 = idx;
                } else if (dist <= d1) {
                    d3 = d2; d2 = d1; d1 = dist;
                    i3 = i2; i2 = i1; i1 = idx;
                } else if (dist <= d2) {
                    d3 = d2; d2 = dist;
                    i3 = i2; i2 = idx;
                } else if (dist <= d3) {
                    d3 = dist; i3 = idx;
                }
            }
        }
    }
    get_status(i0);
    FStat s0 = status_of(i0);
    double sim01 = similarity(d0, d1);
    int fluidState = fstat_at(s0, by);
    if (g_trace) {
        printf("TRACE (%d,%d,%d) dens=%.9g anchors d=%d,%d,%d,%d idx=%d,%d,%d,%d\n", bx,by,bz,density,d0,d1,d2,d3,i0,i1,i2,i3);
        printf("  s0 level=%d type=%d sim01=%.9g fluid=%d\n", s0.level, s0.type, sim01, fluidState);
    }
    if (!(sim01 > 0.0)) {
        if (sim01 >= FLOWING_UPDATE_SIMULARITY) {
            get_status(i1);
            FStat s1 = status_of(i1);
            g_should_schedule = !aq_equ(s0, s1);
        } else g_should_schedule = 0;
        return fluidState;
    }
    if (fluidState == AQ_WATER) {
        FStat below = global_fluid(by - 1);
        if (fstat_at(below, by - 1) == AQ_LAVA) { g_should_schedule = 1; return fluidState; }
    }
    double barrier = NAN;
    get_status(i1);
    FStat s1 = status_of(i1);
    double p1 = sim01 * calculate_pressure(bx, by, bz, &barrier, s0, s1);
    if (g_trace) printf("  s1 level=%d type=%d p1=%.9g\n", s1.level, s1.type, p1);
    if (density + p1 > 0.0) { g_should_schedule = 0; return AQ_SOLID; }

    get_status(i2);
    FStat s2 = status_of(i2);
    double sim02 = similarity(d0, d2);
    if (sim02 > 0.0) {
        double p2 = sim01 * sim02 * calculate_pressure(bx, by, bz, &barrier, s0, s2);
        if (density + p2 > 0.0) { g_should_schedule = 0; return AQ_SOLID; }
    }
    double sim12 = similarity(d1, d2);
    if (sim12 > 0.0) {
        double p3 = sim01 * sim12 * calculate_pressure(bx, by, bz, &barrier, s1, s2);
        if (density + p3 > 0.0) { g_should_schedule = 0; return AQ_SOLID; }
    }
    int mayFlow12 = !aq_equ(s0, s1);
    int mayFlow23 = sim12 >= FLOWING_UPDATE_SIMULARITY && !aq_equ(s1, s2);
    int mayFlow13 = sim02 >= FLOWING_UPDATE_SIMULARITY && !aq_equ(s0, s2);
    if (!mayFlow12 && !mayFlow23 && !mayFlow13) {
        get_status(i3);
        FStat s3 = status_of(i3);
        double sim03 = similarity(d0, d3);
        g_should_schedule = sim02 >= FLOWING_UPDATE_SIMULARITY && sim03 >= FLOWING_UPDATE_SIMULARITY && !aq_equ(s0, s3);
    } else g_should_schedule = 1;
    return fluidState;
}
