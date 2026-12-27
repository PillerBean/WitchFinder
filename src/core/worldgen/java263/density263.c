/* 26.3 density-function port (float32), following the 26.3 JSON graphs:
 * overworld/{temperature,vegetation,continents,erosion,depth,ridges,offset,factor,
 * jaggedness,sloped_cheese,base_3d_noise,preliminary_surface_level,chunk_surface_level,
 * final_density} + caves/{entrances,spaghetti_2d,spaghetti_roughness_function,pillars,noodle}.
 * Both sampleValue (get) and sampleVolume (addToVolume) paths are modeled separately.
 */
#include "density263.h"
#include "wf_tls.h"
#include "noise263.h"
#include "spline.h"

#include <math.h>
#include <string.h>
#include <stdio.h>

#define MODE_GET 0
#define MODE_VOL 1

static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline float lerpf(float a, float p0, float p1) { return p0 + a * (p1 - p0); }
static inline float minf(float a, float b) { return a < b ? a : b; }
static inline float maxf(float a, float b) { return a > b ? a : b; }
static inline float sqf(float v) { return v * v; }
static inline float cubef(float v) { return v * v * v; }

/* GradientFunction.ClampedSampler.compute */
static inline float grad263(int coord, int fromC, int toC, float fromV, float toV) {
    float cf = (toV - fromV) / (float)(toC - fromC);
    int rel = coord - fromC;
    if (rel < 0) rel = 0;
    if (rel > toC - fromC) rel = toC - fromC;
    return fromV + (float)rel * cf;
}

/* LerpFunction sampler with alpha==0 / alpha==1 special cases (alpha from gradient). */
static inline float lerp_alpha(float alpha, float first, float second) {
    if (alpha == 0.0f) return first;
    if (alpha == 1.0f) return second;
    return first + alpha * (second - first);
}

typedef struct { float temp, veg, cont, ero, ridge; } Clim;

/* Per-thread climate noise handles: resolved once per nz263 table generation
 * instead of hashing the id string on every field evaluation.  Handles become
 * stale only when nz263_init() rebuilds for a different seed, which bumps
 * nz263_generation(); we re-resolve then. */
static WF_J263_TLS unsigned g_clim_gen;
static WF_J263_TLS int g_clim_handles_ready;
static WF_J263_TLS int g_clim_world_type = -1;
static WF_J263_TLS const void *g_clim_offset, *g_clim_temp, *g_clim_veg;
static WF_J263_TLS const void *g_clim_cont, *g_clim_ero, *g_clim_ridge;
static WF_J263_TLS int g_d263_world_type;

void d263_set_world_type(int world_type) {
    /* 0 default, 1 large (large climate only), 2 single (default climate/terrain),
     * 3 amplified (default climate, overworld_amplified splines + slide). */
    if (world_type < 0 || world_type > 3) world_type = 0;
    g_d263_world_type = world_type;
}

int d263_world_type(void) { return g_d263_world_type; }

static void resolve_climate_handles(void) {
    const int large = g_d263_world_type == 1;
    unsigned gen = nz263_generation();
    if (g_clim_handles_ready && g_clim_gen == gen && g_clim_world_type == g_d263_world_type)
        return;
    g_clim_offset = nz263_handle("offset");
    g_clim_temp = nz263_handle(large ? "temperature_large" : "temperature");
    g_clim_veg = nz263_handle(large ? "vegetation_large" : "vegetation");
    g_clim_cont = nz263_handle(large ? "continentalness_large" : "continentalness");
    g_clim_ero = nz263_handle(large ? "erosion_large" : "erosion");
    g_clim_ridge = nz263_handle("ridge");
    g_clim_gen = gen;
    g_clim_world_type = g_d263_world_type;
    g_clim_handles_ready = 1;
}

/* Staged climate gate (fast tier): the shifted (x,z) position is derived once
 * from the two offset noise lookups and each field is evaluated lazily.  The
 * expressions below are the exact ones the original climate263() used, so the
 * values are bit-identical; only the redundant recomputation is removed. */
void d263_climate_begin(int bx, int bz, d263_climate_pos *c) {
    resolve_climate_handles();
    float sx = 4.0f * nz263_get_xz_h(g_clim_offset, (double)bx * 0.25, (double)bz * 0.25);
    /* ShiftB is transposed: x = bz*0.25, y = bx*0.25, z = 0 (NOT y=0), so it
     * uses the z=0 handle variant, which is bit-identical to the generic
     * 3-coordinate nz263_get("offset", bz*0.25, bx*0.25, 0.0). */
    float sz = 4.0f * nz263_get_xy_h(g_clim_offset, (double)bz * 0.25, (double)bx * 0.25);
    c->x = (double)bx * 0.25 + (double)sx;
    c->z = (double)bz * 0.25 + (double)sz;
    c->got = 0;
}

float d263_climate_erosion(d263_climate_pos *c) {
    if (!(c->got & 1u)) { c->ero = nz263_get_xz_h(g_clim_ero, c->x, c->z); c->got |= 1u; }
    return c->ero;
}

/* Fast-tier erosion gate: the exact pass/fail decision of
 *   ero = d263_climate_erosion(&c);
 *   if (ero < 0.50f || ero > 1.30f) return false;
 *   if ((long)(ero * 10000.0f) <= 5499) return false;
 * which is equivalent to 0.55f <= ero <= 1.30f (for the float ero values the
 * 10000-quantisation accepts exactly ero >= 0.55f; verified over 16.3M
 * candidates).  Uses the sound partial-sum early exit in noise263 so most
 * rejected candidates never evaluate all 8 erosion Perlin layers.  The exact
 * ero is memoised only when it was actually computed, so any later
 * d263_climate_erosion() on the same struct stays bit-exact. */
int d263_climate_erosion_gate(d263_climate_pos *c) {
    /* LargeBiomes erosion is not capped at 1.30: only the quantized lower
     * bound (eroQ > 5499, i.e. ero >= 0.55f) rejects.  Default keeps the old
     * [0.50, 1.30] window (the lower 0.50 test is subsumed by 0.55). */
    const int large = g_d263_world_type == 1;
    const float hi = large ? 3.4e38f : 1.30f;
    if (c->got & 1u) {
        const float ero = c->ero;
        if (ero < 0.50f || ero > hi) return 0;
        return (long)(ero * 10000.0f) > 5499;
    }
    resolve_climate_handles();
    float v = 0.0f;
    const int r = nz263_get_xz_gate_h(g_clim_ero, c->x, c->z, 0.55f, hi, &v);
    if (r == 0) return 0;
    if (r == 1) { c->ero = v; c->got |= 1u; }
    return 1;
}
float d263_climate_temperature(d263_climate_pos *c) {
    if (!(c->got & 2u)) { c->temp = nz263_get_xz_h(g_clim_temp, c->x, c->z); c->got |= 2u; }
    return c->temp;
}
float d263_climate_ridge(d263_climate_pos *c) {
    if (!(c->got & 4u)) { c->ridge = nz263_get_xz_h(g_clim_ridge, c->x, c->z); c->got |= 4u; }
    return c->ridge;
}
float d263_climate_continent(d263_climate_pos *c) {
    if (!(c->got & 8u)) { c->cont = nz263_get_xz_h(g_clim_cont, c->x, c->z); c->got |= 8u; }
    return c->cont;
}
float d263_climate_vegetation(d263_climate_pos *c) {
    if (!(c->got & 16u)) { c->veg = nz263_get_xz_h(g_clim_veg, c->x, c->z); c->got |= 16u; }
    return c->veg;
}

/* temperature/vegetation/continents/erosion/ridge: shifted noise, xz_scale=0.25, y_scale=0. */
static void climate263(int bx, int bz, int mode, Clim *out) {
    if (mode == MODE_GET) {
        d263_climate_pos c;
        d263_climate_begin(bx, bz, &c);
        out->temp = d263_climate_temperature(&c);
        out->veg = d263_climate_vegetation(&c);
        out->cont = d263_climate_continent(&c);
        out->ero = d263_climate_erosion(&c);
        out->ridge = d263_climate_ridge(&c);
        return;
    }
    float sx, sz;
    /* ShiftA.sampleVolume: NoiseFunction(offset,0.25,0.0) addToVolume then *4.0F */
    sx = 4.0f * nz263_vol("offset", bx, 0, bz, 0.25, 0.0, 1.0f);
    /* ShiftB.sampleVolume: transposed volume, noise.addToVolume(...,0.25,0.25,4.0F) */
    sz = nz263_vol("offset", bz, bx, 0, 0.25, 0.25, 4.0f);
    double x = (double)bx * 0.25 + (double)sx;
    double z = (double)bz * 0.25 + (double)sz;
    const int large = g_d263_world_type == 1;
    out->temp = nz263_get(large ? "temperature_large" : "temperature", x, 0.0, z);
    out->veg = nz263_get(large ? "vegetation_large" : "vegetation", x, 0.0, z);
    out->cont = nz263_get(large ? "continentalness_large" : "continentalness", x, 0.0, z);
    out->ero = nz263_get(large ? "erosion_large" : "erosion", x, 0.0, z);
    out->ridge = nz263_get("ridge", x, 0.0, z);
}

/* ridges_folded = -3.0F * (abs(abs(ridges) + -0.6666667F) + -0.33333334F) (float). */
static inline float folded263(float w) {
    float a = fabsf(w);
    a = a + (-0.6666667f);
    a = fabsf(a);
    a = a + (-0.33333334f);
    return a * (-3.0f);
}

typedef struct { float off, fac, jag; } Splines;

static void spline263(int bx, int bz, int mode, Splines *out) {
    Clim c;
    climate263(bx, bz, mode, &c);
    lysh_noise_point p;
    p.continentalness = c.cont;
    p.erosion = c.ero;
    p.weirdness = c.ridge;
    p.normalized_weirdness = folded263(c.ridge);
    float ro, rf, rj;
    if (g_d263_world_type == 3) {
        /* Amplified: 26.3 overworld_amplified/{offset,factor,jaggedness}.json
         * spline tables (climate remains default). */
        lysh_terrain_splines_263_amplified(&p, &ro, &rf, &rj);
    } else {
        ro = lysh_spline_apply(0, &p);
        rf = lysh_spline_apply(74, &p);
        rj = lysh_spline_apply(103, &p);
    }
    out->off = -0.50375f + ro;
    out->fac = rf;
    out->jag = rj;
}

/* sloped_cheese: 4*qn((depth + jaggedness*half_negative(jagged))*factor) + base_3d_noise */
static float sloped_cheese263(int bx, int by, int bz, int mode) {
    Splines s;
    spline263(bx, bz, mode, &s);
    float depth = grad263(by, -64, 320, 1.5f, -1.5f) + s.off;
    float jn = (mode == MODE_GET)
        ? nz263_get("jagged", (double)bx * 1500.0, 0.0, (double)bz * 1500.0)
        : nz263_vol("jagged", bx, by, bz, 1500.0, 0.0, 1.0f);
    float hn = jn > 0.0f ? jn : jn * 0.5f;             /* half_negative */
    float jt = s.jag * hn;
    float prod = (depth + jt) * s.fac;
    float q = prod > 0.0f ? prod : prod * 0.25f;        /* quarter_negative */
    float left = q * 4.0f;
    float base = (mode == MODE_GET) ? blended263_get(bx, by, bz) : blended263_vol(bx, by, bz);
    return left + base;                                /* add(left=..., right=base) */
}

/* Per-(bx,bz) corner state for the chunk / column MODE_VOL paths.  The spline
 * fields (which include the whole climate shift + 5 climate noises + 3 spline
 * lookups) and the jagged noise are evaluated at the corner only, not for each
 * of the 49 y samples.  nz263_vol("jagged", ..., 1500.0, 0.0, 1.0f) has
 * yScale == 0, so its y term is (double)by * 0.0 == 0.0 for every by and the
 * value is identical for all 49 y (bitwise-verified against the old path).
 * Every expression below is the same one sloped_cheese263() evaluates in
 * MODE_VOL, in the same order, so the per-corner outputs are bit-identical. */
typedef struct { float off, fac, jag, jagged; } D263CornerVol;

static void corner_vol263(int bx, int bz, D263CornerVol *c) {
    Splines s;
    spline263(bx, bz, MODE_VOL, &s);
    c->off = s.off;
    c->fac = s.fac;
    c->jag = s.jag;
    c->jagged = nz263_vol("jagged", bx, -64, bz, 1500.0, 0.0, 1.0f);
}

static float sloped_cheese263_vol_corner(int bx, int by, int bz,
                                         const D263CornerVol *c) {
    float depth = grad263(by, -64, 320, 1.5f, -1.5f) + c->off;
    float jn = c->jagged;
    float hn = jn > 0.0f ? jn : jn * 0.5f;             /* half_negative */
    float jt = c->jag * hn;
    float prod = (depth + jt) * c->fac;
    float q = prod > 0.0f ? prod : prod * 0.25f;        /* quarter_negative */
    float left = q * 4.0f;
    float base = blended263_vol(bx, by, bz);
    return left + base;
}

/* preliminary_surface_level inner density (no jaggedness/base_3d_noise). */
static float psl_density263(int bx, int by, int bz, int mode) {
    Splines s;
    spline263(bx, bz, mode, &s);
    float depth = grad263(by, -64, 320, 1.5f, -1.5f) + s.off;
    float prod = depth * s.fac;
    float q = prod > 0.0f ? prod : prod * 0.25f;
    float c = clampf(-0.703125f + q * 4.0f, -64.0f, 64.0f);
    /* slideOverworld(amplified) (NoiseRouterData.java):
     *   default  : topStart 80 -> topEnd 64 (240..256), bottomTarget 0.1171875
     *   amplified: topStart 16 -> topEnd 0  (304..320), bottomTarget 0.4
     * topTarget is -0.078125 in both. */
    const int amp = g_d263_world_type == 3;
    float a1 = amp ? grad263(by, 304, 320, 1.0f, 0.0f)
                   : grad263(by, 240, 256, 1.0f, 0.0f);
    float a2 = grad263(by, -64, -40, 0.0f, 1.0f);
    float inner = lerp_alpha(a1, -0.078125f, c);
    float left = lerp_alpha(a2, amp ? 0.4f : 0.1171875f, inner);
    return -0.390625f + left;
}

static inline float upper_bound263(int bx, int bz, int mode) {
    Splines s;
    spline263(bx, bz, mode, &s);
    float inner = 0.2734375f / s.fac - s.off;
    float ub = inner * -128.0f + 128.0f;
    return clampf(ub, -40.0f, 320.0f);
}

static float psl_from_upper(int bx, int bz, float ub) {
    int topY = (int)floorf(ub / 8.0f) * 8;
    if (topY <= -64) return -64.0f;
    for (int probe = topY; probe >= -64; probe -= 8) {
        if (psl_density263(bx, probe, bz, MODE_GET) > 0.0f) return (float)probe;
    }
    return -64.0f;
}

/* ---------------- (cave) sub-functions ---------------- */

static inline float noise263_mode(const char *id, int bx, int by, int bz,
                                  double xz, double ys, int mode) {
    if (mode == MODE_GET) return nz263_get(id, (double)bx * xz, (double)by * ys, (double)bz * xz);
    return nz263_vol(id, bx, by, bz, xz, ys, 1.0f);
}

static inline int interval_select_idx(float input, const float *thr, int nthr) {
    for (int i = 0; i < nthr; i++) if (input < thr[i]) return i;
    return nthr;
}

/* spaghetti_roughness_function = ((mod*-0.05)+-0.05) * (|rough|+-0.4) */
static float roughness263(int bx, int by, int bz, int mode) {
    float m = noise263_mode("spaghetti_roughness_modulator", bx, by, bz, 1.0, 1.0, mode);
    float r = noise263_mode("spaghetti_roughness", bx, by, bz, 1.0, 1.0, mode);
    float a = (m * -0.05f) + -0.05f;
    float b = fabsf(r) + -0.4f;
    return a * b;
}

/* entrances = min( cave_entrance(0.75,0.5)+0.37+grad, roughness + clamp(sp3d, -1,1) ) */
static float entrances263(int bx, int by, int bz, int mode) {
    float ce = noise263_mode("cave_entrance", bx, by, bz, 0.75, 0.5, mode);
    float ce2 = (ce + 0.37f) + grad263(by, -10, 30, 0.3f, 0.0f);

    float rough = roughness263(bx, by, bz, mode);
    float rarity = noise263_mode("spaghetti_3d_rarity", bx, by, bz, 2.0, 1.0, mode);
    static const float thr3[3] = {-0.5f, 0.0f, 0.5f};
    static const double sc3[4] = {1.3333333333333333, 1.0, 0.6666666666666666, 0.5};
    static const float mu3[4] = {0.75f, 1.0f, 1.5f, 2.0f};
    int si = interval_select_idx(rarity, thr3, 3);
    float s1 = noise263_mode("spaghetti_3d_1", bx, by, bz, sc3[si], sc3[si], mode) * mu3[si];
    float s2 = noise263_mode("spaghetti_3d_2", bx, by, bz, sc3[si], sc3[si], mode) * mu3[si];
    float mx = maxf(fabsf(s1), fabsf(s2));
    float th = noise263_mode("spaghetti_3d_thickness", bx, by, bz, 1.0, 1.0, mode);
    float term = (th * -0.011500001f) + -0.0765f;
    float sp3 = clampf(mx + term, -1.0f, 1.0f);
    float ent2 = rough + sp3;
    return minf(ce2, ent2);
}

/* spaghetti_2d */
static float spaghetti2d263(int bx, int by, int bz, int mode) {
    float tm = noise263_mode("spaghetti_2d_thickness", bx, by, bz, 2.0, 1.0, mode);
    tm = (tm * -0.34999996f) + -0.95f;

    float mod = noise263_mode("spaghetti_2d_modulator", bx, by, bz, 2.0, 1.0, mode);
    static const float thr5[4] = {-0.75f, -0.5f, 0.5f, 0.75f};
    static const double sc5[5] = {2.0, 1.3333333333333333, 1.0, 0.5, 0.3333333333333333};
    static const float mu5[5] = {0.5f, 0.75f, 1.0f, 2.0f, 3.0f};
    int si = interval_select_idx(mod, thr5, 4);
    float sel = noise263_mode("spaghetti_2d", bx, by, bz, sc5[si], sc5[si], mode) * mu5[si];
    float j = fabsf(sel) + (tm * 0.083f);

    float elev = noise263_mode("spaghetti_2d_elevation", bx, by, bz, 1.0, 0.0, mode);
    float e8 = elev * 8.0f;
    float g = grad263(by, -64, 320, 8.0f, -40.0f);
    float t = fabsf(e8 + g) + tm;
    float cube = t * t * t;
    return clampf(maxf(j, cube), -1.0f, 1.0f);
}

/* pillars = (pillar*2 + (-rareness + -1)) * cube(thickness*0.55 + 0.55) */
static float pillars263(int bx, int by, int bz, int mode) {
    float pil = noise263_mode("pillar", bx, by, bz, 25.0, 0.3, mode);
    float rar = noise263_mode("pillar_rareness", bx, by, bz, 1.0, 1.0, mode);
    float th = noise263_mode("pillar_thickness", bx, by, bz, 1.0, 1.0, mode);
    float a = (pil * 2.0f) + ((rar * -1.0f) + -1.0f);
    float b = cubef((th * 0.55f) + 0.55f);
    return a * b;
}

/* ---------------- final_density inner (inside interpolated / squeeze) ---------------- */

/* Everything final_density does after sloped_cheese; the chunk/column paths
 * pass a precomputed sloped value (corner-cached spline + jagged). */
static float final_inner263_tail(int bx, int by, int bz, int mode, float sloped) {
    float ent = entrances263(bx, by, bz, mode);
    float v;
    if (sloped >= -1000000.0f && sloped < 1.5625f) {
        v = minf(sloped, ent * 5.0f);
    } else {
        float cl = noise263_mode("cave_layer", bx, by, bz, 1.0, 8.0, mode);
        float cc = noise263_mode("cave_cheese", bx, by, bz, 1.0, 0.6666666666666666, mode);
        float c1 = clampf(cc + 0.27f, -1.0f, 1.0f);
        float c2 = clampf((sloped * -0.64f) + 1.5f, 0.0f, 0.5f);
        float house = sqf(cl) * 4.0f + (c1 + c2);
        float sp2 = spaghetti2d263(bx, by, bz, mode);
        float rough = roughness263(bx, by, bz, mode);
        float mm = minf(minf(house, ent), sp2 + rough);
        float pil = pillars263(bx, by, bz, mode);
        float pr = (pil >= -1000000.0f && pil < 0.03f) ? -1000000.0f : pil;
        v = maxf(mm, pr);
    }
    /* slideOverworld(amplified) around the caves value before postProcess(4,8):
     * amplified uses top gradient 304..320 and bottomTarget 0.4 (default 240..256,
     * 0.1171875); same topTarget -0.078125. */
    const int amp = g_d263_world_type == 3;
    float a1 = amp ? grad263(by, 304, 320, 1.0f, 0.0f)
                   : grad263(by, 240, 256, 1.0f, 0.0f);
    float a2 = grad263(by, -64, -40, 0.0f, 1.0f);
    float second = lerp_alpha(a1, -0.078125f, v);
    return lerp_alpha(a2, amp ? 0.4f : 0.1171875f, second);
}

static float final_inner263(int bx, int by, int bz, int mode) {
    return final_inner263_tail(bx, by, bz, mode, sloped_cheese263(bx, by, bz, mode));
}

static inline int floormod(int v, int m) {
    int r = v % m;
    if (r < 0) r += m;
    return r;
}

static inline float squeeze263(float v) {
    float c = clampf(v, -1.0f, 1.0f);
    return c / 2.0f - cubef(c) / 24.0f;
}

/* noodle corner value functions (mode GET for aligned sampleValue, VOL for corners) */
static inline int noodle_y_in_range(int y) { return y >= -60 && y <= 320; }
static inline float noodle_n_val(int bx, int by, int bz, int mode) {
    if (!noodle_y_in_range(by)) return -1.0f;
    return noise263_mode("noodle", bx, by, bz, 1.0, 1.0, mode);
}
static inline float noodle_thick_val(int bx, int by, int bz, int mode) {
    if (!noodle_y_in_range(by)) return 0.0f;
    float v = noise263_mode("noodle_thickness", bx, by, bz, 1.0, 1.0, mode);
    return (v * -0.025f) + -0.075f;
}
static inline float noodle_ridge_val(const char *id, int bx, int by, int bz, int mode) {
    if (!noodle_y_in_range(by)) return 0.0f;
    return noise263_mode(id, bx, by, bz, 2.6666666666666665, 2.6666666666666665, mode);
}
typedef float (*noodle_fn)(int, int, int, int);

/* Mth.lerp3(xa, ya, za, ...) */
static inline float lerp3f(float a1, float a2, float a3,
                           float x000, float x100, float x010, float x110,
                           float x001, float x101, float x011, float x111) {
    float l0 = lerpf(a1, x000, x100), l1 = lerpf(a1, x010, x110);
    float l2 = lerpf(a1, x001, x101), l3 = lerpf(a1, x011, x111);
    return lerpf(a3, lerpf(a2, l0, l1), lerpf(a2, l2, l3));
}

/* InterpolatedFunction.sampleValue for a noodle sub-function (cell 4/8/4). */
static float noodle_interp_get(noodle_fn fn, int bx, int by, int bz) {
    int xc = floormod(bx, 4), yc = floormod(by, 8), zc = floormod(bz, 4);
    if (xc == 0 && yc == 0 && zc == 0) return fn(bx, by, bz, MODE_GET);
    int x0 = bx - xc, y0 = by - yc, z0 = bz - zc;
    float v[2][2][2];
    for (int dz = 0; dz < 2; dz++)
        for (int dx = 0; dx < 2; dx++)
            for (int dy = 0; dy < 2; dy++)
                v[dz][dx][dy] = fn(x0 + dx * 4, y0 + dy * 8, z0 + dz * 4, MODE_VOL);
    return lerp3f((float)xc / 4.0f, (float)yc / 8.0f, (float)zc / 4.0f,
                  v[0][0][0], v[0][1][0], v[0][0][1], v[0][1][1],
                  v[1][0][0], v[1][1][0], v[1][0][1], v[1][1][1]);
}

/* ---------------- public get wrappers ---------------- */

float d263_temperature_get(int bx, int by, int bz) { Clim c; climate263(bx, bz, MODE_GET, &c); return c.temp; }
float d263_vegetation_get(int bx, int by, int bz) { Clim c; climate263(bx, bz, MODE_GET, &c); return c.veg; }
float d263_continents_get(int bx, int by, int bz) { Clim c; climate263(bx, bz, MODE_GET, &c); return c.cont; }
float d263_erosion_get(int bx, int by, int bz) { Clim c; climate263(bx, bz, MODE_GET, &c); return c.ero; }
float d263_ridges_get(int bx, int by, int bz) { Clim c; climate263(bx, bz, MODE_GET, &c); return c.ridge; }
float d263_ridges_folded_get(int bx, int by, int bz) { Clim c; climate263(bx, bz, MODE_GET, &c); return folded263(c.ridge); }

float d263_depth_get(int bx, int by, int bz) {
    Splines s; spline263(bx, bz, MODE_GET, &s);
    return grad263(by, -64, 320, 1.5f, -1.5f) + s.off;
}
float d263_offset_get(int bx, int by, int bz) { Splines s; spline263(bx, bz, MODE_GET, &s); return s.off; }
float d263_factor_get(int bx, int by, int bz) { Splines s; spline263(bx, bz, MODE_GET, &s); return s.fac; }
float d263_jaggedness_get(int bx, int by, int bz) { Splines s; spline263(bx, bz, MODE_GET, &s); return s.jag; }
float d263_sloped_cheese_get(int bx, int by, int bz) { return sloped_cheese263(bx, by, bz, MODE_GET); }
float d263_base3d_get(int bx, int by, int bz) { return blended263_get(bx, by, bz); }
float d263_psl_get(int bx, int bz) { return psl_from_upper(bx, bz, upper_bound263(bx, bz, MODE_GET)); }
float d263_psl_vol(int bx, int bz) { return psl_from_upper(bx, bz, upper_bound263(bx, bz, MODE_VOL)); }

float d263_chunk_surface_level_get(int bx, int by, int bz) {
    int xc = floormod(bx, 16), zc = floormod(bz, 16);
    if (xc == 0 && zc == 0) return d263_psl_get(bx, bz);
    int x0 = bx - xc, z0 = bz - zc;
    /* yInCell is always 0 (cellSizeY=1); corners are PSL sampleVolume values (upperBound vol, probes get) */
    float v000 = d263_psl_vol(x0, z0), v100 = d263_psl_vol(x0 + 16, z0);
    float v001 = d263_psl_vol(x0, z0 + 16), v101 = d263_psl_vol(x0 + 16, z0 + 16);
    float ax = (float)xc / 16.0f, az = (float)zc / 16.0f;
    return lerpf(az, lerpf(ax, v000, v100), lerpf(ax, v001, v101));
}

float d263_final_get(int bx, int by, int bz) {
    int xc = floormod(bx, 4), yc = floormod(by, 8), zc = floormod(bz, 4);
    float inner;
    if (xc == 0 && yc == 0 && zc == 0) {
        inner = final_inner263(bx, by, bz, MODE_GET) * 0.64f;
    } else {
        int x0 = bx - xc, y0 = by - yc, z0 = bz - zc;
        float v[2][2][2];
        for (int dz = 0; dz < 2; dz++)
            for (int dx = 0; dx < 2; dx++)
                for (int dy = 0; dy < 2; dy++)
                    v[dz][dx][dy] = final_inner263(x0 + dx * 4, y0 + dy * 8, z0 + dz * 4, MODE_VOL) * 0.64f;
        inner = lerp3f((float)xc / 4.0f, (float)yc / 8.0f, (float)zc / 4.0f,
                       v[0][0][0], v[0][1][0], v[0][0][1], v[0][1][1],
                       v[1][0][0], v[1][1][0], v[1][0][1], v[1][1][1]);
    }
    float sq = squeeze263(inner);
    /* noodle sampleValue */
    float n = noodle_interp_get(noodle_n_val, bx, by, bz);
    float nd;
    if (n >= -1000000.0f && n < 0.0f) {
        nd = 64.0f;
    } else {
        float th = noodle_interp_get(noodle_thick_val, bx, by, bz);
        /* ridge a/b need distinct ids: handled by separate helpers below */
        extern float noodle_interp_ridge(int which, int bx, int by, int bz);
        float ra = noodle_interp_ridge(0, bx, by, bz);
        float rb = noodle_interp_ridge(1, bx, by, bz);
        nd = th + maxf(fabsf(ra), fabsf(rb)) * 1.5f;
    }
    return minf(sq, nd) + 0.0f;
}

/* ridge helpers (separate ids) */
static float noodle_ridgeA_fn(int bx, int by, int bz, int mode) { return noodle_ridge_val("noodle_ridge_a", bx, by, bz, mode); }
static float noodle_ridgeB_fn(int bx, int by, int bz, int mode) { return noodle_ridge_val("noodle_ridge_b", bx, by, bz, mode); }
float noodle_interp_ridge(int which, int bx, int by, int bz) {
    return noodle_interp_get(which == 0 ? noodle_ridgeA_fn : noodle_ridgeB_fn, bx, by, bz);
}

/* ---------------- fillCell + chunk / column sampleVolume ---------------- */

typedef float (*corner_fn_t)(int, int, int, int); /* bx,by,bz,mode */

static WF_J263_TLS int g_upscale_264 = 0;
void d263_set_upscale_264(int enabled) { g_upscale_264 = enabled ? 1 : 0; }

/* 26.4 UpscaleFunction.interpolate_linear: x first, then z, coefficients
 * c1=1-alpha,c2=alpha, and y as v0 + ((v1-v0)*(1/8))*y (multiplication, not
 * accumulation).  The corner set / cell sizes are unchanged from 26.3. */
static void fill_chunk_corners264(const float corners[25][49], float *out) {
    for (int cellZ = 0; cellZ < 4; cellZ++) {
        int nextCellZ = cellZ + 1;
        for (int cellX = 0; cellX < 4; cellX++) {
            int nextCellX = cellX + 1;
            const float *c000 = corners[cellX * 5 + cellZ];
            const float *c100 = corners[nextCellX * 5 + cellZ];
            const float *c001 = corners[cellX * 5 + nextCellZ];
            const float *c101 = corners[nextCellX * 5 + nextCellZ];
            for (int cellY = 0; cellY < 48; cellY++) {
                int nextCellY = cellY + 1;
                float v000 = c000[cellY], v100 = c100[cellY];
                float v010 = c000[nextCellY], v110 = c100[nextCellY];
                float v001 = c001[cellY], v101 = c101[cellY];
                float v011 = c001[nextCellY], v111 = c101[nextCellY];
                for (int z = 0; z < 4; z++) {
                    float alphaZ = (float)z * 0.25f;
                    float c1z = 1.0f - alphaZ, c2z = alphaZ;
                    for (int x = 0; x < 4; x++) {
                        float alphaX = (float)x * 0.25f;
                        float c1x = 1.0f - alphaX, c2x = alphaX;
                        float s00 = c1x * v000 + c2x * v100;
                        float s10 = c1x * v010 + c2x * v110;
                        float s01 = c1x * v001 + c2x * v101;
                        float s11 = c1x * v011 + c2x * v111;
                        float a0 = c1z * s00 + c2z * s01;
                        float a1 = c1z * s10 + c2z * s11;
                        float step = (a1 - a0) * 0.125f;
                        int bz = cellZ * 4 + z;
                        int bx = cellX * 4 + x;
                        float *o = &out[(bz * 16 + bx) * 384 + cellY * 8];
                        for (int y = 0; y < 8; y++) o[y] = a0 + step * (float)y;
                    }
                }
            }
        }
    }
}

/* Fill a 16x384x16 chunk from 5x5x49 corner values; corners[gx*5+gz][k], bx=minX+gx*4, by=-64+k*8, bz=minZ+gz*4. */
static void fill_chunk_corners(const float corners[25][49], float *out) {
    for (int cellZ = 0; cellZ < 4; cellZ++) {
        int nextCellZ = cellZ + 1;
        for (int cellX = 0; cellX < 4; cellX++) {
            int nextCellX = cellX + 1;
            const float *c000 = corners[cellX * 5 + cellZ];
            const float *c100 = corners[nextCellX * 5 + cellZ];
            const float *c001 = corners[cellX * 5 + nextCellZ];
            const float *c101 = corners[nextCellX * 5 + nextCellZ];
            for (int cellY = 0; cellY < 48; cellY++) {
                int nextCellY = cellY + 1;
                float v000 = c000[cellY], v100 = c100[cellY], v010 = c000[nextCellY], v110 = c100[nextCellY];
                float v001 = c001[cellY], v101 = c101[cellY], v011 = c001[nextCellY], v111 = c101[nextCellY];
                /* fillCell */
                for (int z = 0; z < 4; z++) {
                    float alphaZ = (float)z * 0.25f;
                    float v00_ = lerpf(alphaZ, v000, v001);
                    float v01_ = lerpf(alphaZ, v010, v011);
                    float v10_ = lerpf(alphaZ, v100, v101);
                    float v11_ = lerpf(alphaZ, v110, v111);
                    for (int x = 0; x < 4; x++) {
                        float alphaX = (float)x * 0.25f;
                        float v_0_ = lerpf(alphaX, v00_, v10_);
                        float v_1_ = lerpf(alphaX, v01_, v11_);
                        float step = (v_1_ - v_0_) * 0.125f;
                        float value = v_0_;
                        int bz = cellZ * 4 + z;
                        int bx = cellX * 4 + x;
                        float *o = &out[(bz * 16 + bx) * 384 + cellY * 8];
                        for (int y = 0; y < 8; y++) { o[y] = value; value += step; }
                    }
                }
            }
        }
    }
}

void d263_final_chunk(int chunk_x, int chunk_z, float *out) {
    int minX = chunk_x * 16, minZ = chunk_z * 16;
    float mainc[25][49], nc[25][49], tc[25][49], rac[25][49], rbc[25][49];
    for (int gx = 0; gx < 5; gx++) {
        for (int gz = 0; gz < 5; gz++) {
            int bx = minX + gx * 4, bz = minZ + gz * 4;
            int idx = gx * 5 + gz;
            D263CornerVol cv;
            corner_vol263(bx, bz, &cv);
            for (int k = 0; k < 49; k++) {
                int by = -64 + k * 8;
                float sloped = sloped_cheese263_vol_corner(bx, by, bz, &cv);
                mainc[idx][k] = final_inner263_tail(bx, by, bz, MODE_VOL, sloped) * 0.64f;
                nc[idx][k] = noodle_n_val(bx, by, bz, MODE_VOL);
                tc[idx][k] = noodle_thick_val(bx, by, bz, MODE_VOL);
                rac[idx][k] = noodle_ridgeA_fn(bx, by, bz, MODE_VOL);
                rbc[idx][k] = noodle_ridgeB_fn(bx, by, bz, MODE_VOL);
            }
        }
    }
    static WF_J263_TLS float mainA[98304], nA[98304], tA[98304], raA[98304], rbA[98304];
    if (g_upscale_264) {
        fill_chunk_corners264(mainc, mainA);
        fill_chunk_corners264(nc, nA);
        fill_chunk_corners264(tc, tA);
        fill_chunk_corners264(rac, raA);
        fill_chunk_corners264(rbc, rbA);
    } else {
        fill_chunk_corners(mainc, mainA);
        fill_chunk_corners(nc, nA);
        fill_chunk_corners(tc, tA);
        fill_chunk_corners(rac, raA);
        fill_chunk_corners(rbc, rbA);
    }
    for (int i = 0; i < 98304; i++) {
        float sq = squeeze263(mainA[i]);
        float nd;
        if (nA[i] >= -1000000.0f && nA[i] < 0.0f) {
            nd = 64.0f;
        } else {
            nd = tA[i] + maxf(fabsf(raA[i]), fabsf(rbA[i])) * 1.5f;
        }
        out[i] = minf(sq, nd) + 0.0f;
    }
}

/* 1x384x1 column sampleVolume. */
void d263_final_col(int bx, int bz, float *out) {
    int xc = floormod(bx, 4), zc = floormod(bz, 4);
    int x0 = bx - xc, z0 = bz - zc;
    int sx = (xc == 0) ? 1 : 2;
    int sz = (zc == 0) ? 1 : 2;
    float mainc[2][2][49], nc[2][2][49], tc[2][2][49], rac[2][2][49], rbc[2][2][49];
    for (int ix = 0; ix < sx; ix++) for (int iz = 0; iz < sz; iz++) {
        int cx = x0 + ix * 4, cz = z0 + iz * 4;
        D263CornerVol cv;
        corner_vol263(cx, cz, &cv);
        for (int k = 0; k < 49; k++) {
            int by = -64 + k * 8;
            float sloped = sloped_cheese263_vol_corner(cx, by, cz, &cv);
            mainc[ix][iz][k] = final_inner263_tail(cx, by, cz, MODE_VOL, sloped) * 0.64f;
            nc[ix][iz][k] = noodle_n_val(cx, by, cz, MODE_VOL);
            tc[ix][iz][k] = noodle_thick_val(cx, by, cz, MODE_VOL);
            rac[ix][iz][k] = noodle_ridgeA_fn(cx, by, cz, MODE_VOL);
            rbc[ix][iz][k] = noodle_ridgeB_fn(cx, by, cz, MODE_VOL);
        }
    }
    /* fillCell over output 1x384x1: cellOutputX=-xc, cellOutputZ=-zc */
    for (int cellY = 0; cellY < 48; cellY++) {
        int nY = cellY + 1;
        float v000 = mainc[0][0][cellY];
        float v100 = (sx == 2) ? mainc[1][0][cellY] : v000;
        float v010 = mainc[0][0][nY];
        float v110 = (sx == 2) ? mainc[1][0][nY] : v010;
        float v001 = (sz == 2) ? mainc[0][1][cellY] : v000;
        float v101 = (sx == 2) ? ((sz == 2) ? mainc[1][1][cellY] : mainc[1][0][cellY]) : v001;
        float v011 = (sz == 2) ? mainc[0][1][nY] : v010;
        float v111 = (sx == 2) ? ((sz == 2) ? mainc[1][1][nY] : mainc[1][0][nY]) : v011;
        float alphaX = (float)xc * 0.25f, alphaZ = (float)zc * 0.25f;
        float v00_ = lerpf(alphaZ, v000, v001);
        float v01_ = lerpf(alphaZ, v010, v011);
        float v10_ = lerpf(alphaZ, v100, v101);
        float v11_ = lerpf(alphaZ, v110, v111);
        float v_0_ = lerpf(alphaX, v00_, v10_);
        float v_1_ = lerpf(alphaX, v01_, v11_);
        float step = (v_1_ - v_0_) * 0.125f;
        float value = v_0_;
        for (int y = 0; y < 8; y++) { out[cellY * 8 + y] = value; value += step; }
    }
    /* noodles: same fill, then combine; do arrays in-place (4 small arrays) */
    float nout[384], tout[384], raout[384], rbout[384];
    {
        float a[2][2][49];
        memcpy(a, nc, sizeof(a));
        for (int cellY = 0; cellY < 48; cellY++) {
            int nY = cellY + 1;
            float v000 = a[0][0][cellY], v100 = (sx == 2) ? a[1][0][cellY] : v000, v010 = a[0][0][nY], v110 = (sx == 2) ? a[1][0][nY] : v010;
            float v001 = (sz == 2) ? a[0][1][cellY] : v000, v101 = (sx == 2) ? ((sz == 2) ? a[1][1][cellY] : a[1][0][cellY]) : v001;
            float v011 = (sz == 2) ? a[0][1][nY] : v010, v111 = (sx == 2) ? ((sz == 2) ? a[1][1][nY] : a[1][0][nY]) : v011;
            float alphaX = (float)xc * 0.25f, alphaZ = (float)zc * 0.25f;
            float v00_ = lerpf(alphaZ, v000, v001), v01_ = lerpf(alphaZ, v010, v011), v10_ = lerpf(alphaZ, v100, v101), v11_ = lerpf(alphaZ, v110, v111);
            float v_0_ = lerpf(alphaX, v00_, v10_), v_1_ = lerpf(alphaX, v01_, v11_);
            float step = (v_1_ - v_0_) * 0.125f, value = v_0_;
            for (int y = 0; y < 8; y++) { nout[cellY * 8 + y] = value; value += step; }
        }
    }
    for (int which = 0; which < 3; which++) {
        float a[2][2][49];
        if (which == 0) memcpy(a, tc, sizeof(a));
        else if (which == 1) memcpy(a, rac, sizeof(a));
        else memcpy(a, rbc, sizeof(a));
        float *dst = (which == 0) ? tout : (which == 1 ? raout : rbout);
        for (int cellY = 0; cellY < 48; cellY++) {
            int nY = cellY + 1;
            float v000 = a[0][0][cellY], v100 = (sx == 2) ? a[1][0][cellY] : v000, v010 = a[0][0][nY], v110 = (sx == 2) ? a[1][0][nY] : v010;
            float v001 = (sz == 2) ? a[0][1][cellY] : v000, v101 = (sx == 2) ? ((sz == 2) ? a[1][1][cellY] : a[1][0][cellY]) : v001;
            float v011 = (sz == 2) ? a[0][1][nY] : v010, v111 = (sx == 2) ? ((sz == 2) ? a[1][1][nY] : a[1][0][nY]) : v011;
            float alphaX = (float)xc * 0.25f, alphaZ = (float)zc * 0.25f;
            float v00_ = lerpf(alphaZ, v000, v001), v01_ = lerpf(alphaZ, v010, v011), v10_ = lerpf(alphaZ, v100, v101), v11_ = lerpf(alphaZ, v110, v111);
            float v_0_ = lerpf(alphaX, v00_, v10_), v_1_ = lerpf(alphaX, v01_, v11_);
            float step = (v_1_ - v_0_) * 0.125f, value = v_0_;
            for (int y = 0; y < 8; y++) { dst[cellY * 8 + y] = value; value += step; }
        }
    }
    /* combine into out (mainA already in out) */
    static WF_J263_TLS float m[384];
    memcpy(m, out, sizeof(m));
    for (int i = 0; i < 384; i++) {
        float sq = squeeze263(m[i]);
        float nd;
        if (nout[i] >= -1000000.0f && nout[i] < 0.0f) nd = 64.0f;
        else nd = tout[i] + maxf(fabsf(raout[i]), fabsf(rbout[i])) * 1.5f;
        out[i] = minf(sq, nd) + 0.0f;
    }
}

float d263_chunk_surface_level_vol(int chunk_x, int chunk_z, float *out) {
    int minX = chunk_x * 16, minZ = chunk_z * 16;
    float v000 = d263_psl_vol(minX, minZ), v100 = d263_psl_vol(minX + 16, minZ);
    float v001 = d263_psl_vol(minX, minZ + 16), v101 = d263_psl_vol(minX + 16, minZ + 16);
    for (int z = 0; z < 16; z++) {
        float az = (float)z / 16.0f;
        for (int x = 0; x < 16; x++) {
            float ax = (float)x / 16.0f;
            float v = lerpf(az, lerpf(ax, v000, v100), lerpf(ax, v001, v101));
            float *o = &out[(z * 16 + x) * 384];
            for (int y = 0; y < 384; y++) o[y] = v;
        }
    }
    return 0.0f;
}

void d263_init(uint64_t seed) { nz263_init(seed); }

void d263_dbg2(int bx, int by, int bz, float *out /* 12 */) {
    int mode = MODE_VOL;
    float sloped = sloped_cheese263(bx, by, bz, mode);
    float ent = entrances263(bx, by, bz, mode);
    float cl = noise263_mode("cave_layer", bx, by, bz, 1.0, 8.0, mode);
    float cc = noise263_mode("cave_cheese", bx, by, bz, 1.0, 0.6666666666666666, mode);
    float c1 = clampf(cc + 0.27f, -1.0f, 1.0f);
    float c2 = clampf((sloped * -0.64f) + 1.5f, 0.0f, 0.5f);
    float house = sqf(cl) * 4.0f + (c1 + c2);
    float sp2 = spaghetti2d263(bx, by, bz, mode);
    float rough = roughness263(bx, by, bz, mode);
    float mm = minf(minf(house, ent), sp2 + rough);
    float pil = pillars263(bx, by, bz, mode);
    float pr = (pil >= -1000000.0f && pil < 0.03f) ? -1000000.0f : pil;
    float v = maxf(mm, pr);
    float inner = final_inner263(bx, by, bz, mode);
    out[0]=sloped; out[1]=ent; out[2]=cl; out[3]=cc; out[4]=c1; out[5]=c2; out[6]=house;
    out[7]=sp2; out[8]=rough; out[9]=mm; out[10]=pil; out[11]=v; out[12]=inner;
}

void d263_dbg(int bx, int by, int bz, float *sloped, float *ent, float *inner, float *squeezed, float *noodle, float *final) {
    *sloped = sloped_cheese263(bx, by, bz, MODE_GET);
    *ent = entrances263(bx, by, bz, MODE_GET);
    *inner = final_inner263(bx, by, bz, MODE_GET);
    *squeezed = squeeze263(*inner * 0.64f);
    *noodle = 0.0f;
    *final = d263_final_get(bx, by, bz);
}

void d263_spline_col(int bx, int bz, float *o, float *f, float *j) {
    Splines s; spline263(bx, bz, MODE_VOL, &s);
    *o = s.off; *f = s.fac; *j = s.jag;
}
float d263_sloped_col(int bx, int by, int bz) { return sloped_cheese263(bx, by, bz, MODE_VOL); }

/* ---- wrappers for 22-function subfunction tests (GET path) ---- */
float d263_entrances_get(int bx,int by,int bz){return entrances263(bx,by,bz,MODE_GET);}
float d263_pillars_get(int bx,int by,int bz){return pillars263(bx,by,bz,MODE_GET);}
float d263_spaghetti_2d_get(int bx,int by,int bz){return spaghetti2d263(bx,by,bz,MODE_GET);}
float d263_spaghetti_roughness_function_get(int bx,int by,int bz){return roughness263(bx,by,bz,MODE_GET);}
float d263_spaghetti_2d_thickness_modulator_get(int bx,int by,int bz){
    float tm = noise263_mode("spaghetti_2d_thickness", bx, by, bz, 2.0, 1.0, MODE_GET);
    return (tm * -0.34999996f) + -0.95f;
}
float d263_noodle_get(int bx,int by,int bz){
    float n = noodle_interp_get(noodle_n_val, bx, by, bz);
    if (n >= -1000000.0f && n < 0.0f) return 64.0f;
    float th = noodle_interp_get(noodle_thick_val, bx, by, bz);
    float ra = noodle_interp_ridge(0, bx, by, bz);
    float rb = noodle_interp_ridge(1, bx, by, bz);
    return th + maxf(fabsf(ra), fabsf(rb)) * 1.5f;
}
