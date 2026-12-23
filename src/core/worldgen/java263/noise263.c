/* 26.3 float32 noise stack: NormalNoise (NoiseStack of PerlinNoise) + BlendedNoise.
 * Formulas copied from 26.3 decomp:
 *   synth/GradientNoise.java, synth/PerlinNoise.java, synth/SmearedPerlinNoise.java,
 *   synth/NormalNoise.java, synth/NoiseStack.java, synth/BlendedNoise.java,
 *   util/Mth.java (smoothstep/lerp/lerp2/lerp3), world/level/levelgen/XoroshiroRandomSource.java.
 */
#include "noise263.h"
#include "wf_tls.h"
#include "noise_table_263.h"
#include "rng.h"

#include <math.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

#if defined(_MSC_VER)
#pragma fp_contract(off)
#endif
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 199901L
#pragma STDC FP_CONTRACT OFF
#endif

#if defined(_MSC_VER)
#define NZ_FORCEINLINE __forceinline
#else
#define NZ_FORCEINLINE inline
#endif

#define NZ_INPUT_FACTOR 1.0181268882175227

static const float GRAD[16][3] = {
    {1,1,0},{-1,1,0},{1,-1,0},{-1,-1,0},{1,0,1},{-1,0,1},{1,0,-1},{-1,0,-1},
    {0,1,1},{0,-1,1},{0,1,-1},{0,-1,-1},{1,1,0},{0,-1,1},{-1,1,0},{0,-1,-1}
};

static NZ_FORCEINLINE float flerp(float a, float p0, float p1) { return p0 + a * (p1 - p0); }
static NZ_FORCEINLINE float flerp2(float a1, float a2, float x00, float x10, float x01, float x11) {
    return flerp(a2, flerp(a1, x00, x10), flerp(a1, x01, x11));
}
static NZ_FORCEINLINE float flerp3(float a1, float a2, float a3,
                           float x000, float x100, float x010, float x110,
                           float x001, float x101, float x011, float x111) {
    return flerp(a3, flerp2(a1, a2, x000, x100, x010, x110), flerp2(a1, a2, x001, x101, x011, x111));
}
static NZ_FORCEINLINE float fsmoothstep(float x) { return x * x * x * (x * (x * 6.0f - 15.0f) + 10.0f); }

/* Inline floor.  The default MSVC x64 target has SSE2 only (no roundsd), so
 * floor() compiles to a CRT call; two to three of those per Perlin sample were
 * a large share of the noise cost.  For |x| < 2^31 the result is exactly
 * floor(x) via a truncating convert plus one compare; out-of-range values
 * (never produced by the block-coordinate callers) fall back to floor(). */
static NZ_FORCEINLINE int floor263_i(double x) {
    if (x >= -2147483648.0 && x < 2147483648.0) {
        int i = (int)x;
        return i > x ? i - 1 : i;
    }
    return (int)floor(x);
}
static NZ_FORCEINLINE double floor263(double x) {
    if (x >= -2147483648.0 && x < 2147483648.0) {
        int i = (int)x;
        return (double)(i > x ? i - 1 : i);
    }
    return floor(x);
}

/* 26.3 XoroshiroRandomSource.nextDouble(): nextBits(53) * 1.110223E-16F (float multiply, then widen). */
static double xr_next_double_263(xoroshiro_t *s) {
    /* javap: nextBits(53) -> l2d; ldc2_w 1.1102230246251565E-16d; dmul (NOT float!) */
    uint64_t bits = lysh_xr_next_long(s) >> 11;
    return (double)(int64_t)bits * 1.1102230246251565e-16;
}
double nz_next_double_263(void) { return 1.1102230246251565e-16 * 8388607.0; }

static NZ_FORCEINLINE double wrap263(double x) {
    /* GradientNoise.wrap: half-round-off = Math.nextDown(1.6777216E7); 3.3554432E7 */
    const double half = 16777215.999999998;
    if (x >= -half && x < half) return x;
    return x - floor263(x / 33554432.0 + 0.5) * 33554432.0;
}

typedef struct {
    double ox, oy, oz;
    /* perm[0..255] is the permutation; perm[256..511] mirrors it.  The
     * hash lookups after the first one always index a value in [0,255] plus a
     * normalized (0..255) integer coordinate, i.e. [0,511], so the mirror lets
     * them skip the per-lookup &0xFF mask.  Exports still copy only the first
     * 256 bytes (byte-identical to before). */
    unsigned char perm[512];
    /* y == 0.0 fast path (climate noise): Perlin's y setup is constant per
     * layer, and each corner's g1*ry term depends only on the hash.  These are
     * derived at init with exactly the same float expressions the generic
     * perlin_sample_and_lerp/grad_dot use, so perlin_get_y0 is bit-identical. */
    int fy0;
    float ry0, ay0;
    float gy0[16], gy1[16]; /* GRAD[h][1] * ry0, GRAD[h][1] * (ry0 - 1.0f) */
    /* z == 0.0 fast path (ShiftB offset): same idea with z constant. */
    int fz0;
    float rz0, az0;
    float gz0[16], gz1[16]; /* GRAD[h][2] * rz0, GRAD[h][2] * (rz0 - 1.0f) */
} PNoise;

static void perlin_init(PNoise *p, xoroshiro_t *rng) {
    p->ox = xr_next_double_263(rng) * 256.0;
    p->oy = xr_next_double_263(rng) * 256.0;
    p->oz = xr_next_double_263(rng) * 256.0;
    for (int i = 0; i < 256; i++) p->perm[i] = (unsigned char)i;
    for (int i = 0; i < 256; i++) {
        int j = lysh_xr_next_int_bound(rng, 256 - i);
        unsigned char t = p->perm[i];
        p->perm[i] = p->perm[j + i];
        p->perm[j + i] = t;
    }
    for (int i = 0; i < 256; i++) p->perm[i + 256] = p->perm[i];
    p->fy0 = (int)floor(p->oy);
    p->ry0 = (float)(p->oy - p->fy0);
    p->ay0 = fsmoothstep(p->ry0);
    for (int i = 0; i < 16; i++) {
        p->gy0[i] = GRAD[i][1] * p->ry0;
        p->gy1[i] = GRAD[i][1] * (p->ry0 - 1.0f);
    }
    p->fz0 = (int)floor(p->oz);
    p->rz0 = (float)(p->oz - p->fz0);
    p->az0 = fsmoothstep(p->rz0);
    for (int i = 0; i < 16; i++) {
        p->gz0[i] = GRAD[i][2] * p->rz0;
        p->gz1[i] = GRAD[i][2] * (p->rz0 - 1.0f);
    }
}

static NZ_FORCEINLINE int permute(const PNoise *p, int x) { return (int)(p->perm[x & 0xFF] & 0xFF); }

static NZ_FORCEINLINE float grad_dot(int hash, float x, float y, float z) {
    const float *g = GRAD[hash & 15];
    float t = (float)g[0] * x + (float)g[1] * y;
    return t + (float)g[2] * z;
}
static NZ_FORCEINLINE float grad_dot_xz(int hash, float x, float z) {
    const float *g = GRAD[hash & 15];
    return (float)g[0] * x + (float)g[2] * z;
}

/* PerlinNoise.get: relative coords float, x/y/z alphas from original relative y (same as relative y for Perlin). */
static NZ_FORCEINLINE float perlin_sample_and_lerp(const PNoise *p, int x, int y, int z,
                                    float rx, float ry, float rz, float origRy) {
    /* Normalize the integer cell coordinates to 0..255: every later hash lookup
     * indexes a perm value (0..255) plus such a coordinate (+1), i.e. 0..511,
     * so the mirrored perm table can be indexed without the &0xFF mask. */
    int xq = x & 0xFF, yq = y & 0xFF, zq = z & 0xFF;
    int x0 = p->perm[xq], x1 = p->perm[(xq + 1) & 0xFF];
    int xy00 = p->perm[x0 + yq], xy01 = p->perm[x0 + yq + 1];
    int xy10 = p->perm[x1 + yq], xy11 = p->perm[x1 + yq + 1];
    float ax = fsmoothstep(rx), ay = fsmoothstep(origRy), az = fsmoothstep(rz);
    /* Same expression tree as flerp3(ax, ay, az, d000..d111), evaluated pair
     * by pair so only two corner dots are live at a time. */
    float d0 = grad_dot(p->perm[xy00 + zq], rx, ry, rz);
    float d1 = grad_dot(p->perm[xy10 + zq], rx - 1.0f, ry, rz);
    float a0 = d0 + ax * (d1 - d0);
    d0 = grad_dot(p->perm[xy01 + zq], rx, ry - 1.0f, rz);
    d1 = grad_dot(p->perm[xy11 + zq], rx - 1.0f, ry - 1.0f, rz);
    float a1 = d0 + ax * (d1 - d0);
    float b0 = a0 + ay * (a1 - a0);
    d0 = grad_dot(p->perm[xy00 + zq + 1], rx, ry, rz - 1.0f);
    d1 = grad_dot(p->perm[xy10 + zq + 1], rx - 1.0f, ry, rz - 1.0f);
    a0 = d0 + ax * (d1 - d0);
    d0 = grad_dot(p->perm[xy01 + zq + 1], rx, ry - 1.0f, rz - 1.0f);
    d1 = grad_dot(p->perm[xy11 + zq + 1], rx - 1.0f, ry - 1.0f, rz - 1.0f);
    a1 = d0 + ax * (d1 - d0);
    float b1 = a0 + ay * (a1 - a0);
    return b0 + az * (b1 - b0);
}

static NZ_FORCEINLINE float perlin_get(const PNoise *p, double _x, double _y, double _z) {
    double x = wrap263(_x) + p->ox, y = wrap263(_y) + p->oy, z = wrap263(_z) + p->oz;
    int fx = floor263_i(x), fy = floor263_i(y), fz = floor263_i(z);
    float rx = (float)(x - fx), ry = (float)(y - fy), rz = (float)(z - fz);
    return perlin_sample_and_lerp(p, fx, fy, fz, rx, ry, rz, ry);
}

/* Same gradient dot as grad_dot(), with the constant g1*ry term precomputed. */
static NZ_FORCEINLINE float grad_dot_y0(float gx, float gy, float gz, float x, float z) {
    float t = gx * x + gy;
    return t + gz * z;
}

/* y == 0.0 specialisation of perlin_sample_and_lerp: fy/ry/ay and the g1*ry
 * terms are per-layer constants, so the eight corner dots reduce to
 * gx*rx + (g1*ry0) + gz*rz with the exact same rounding order. */
static NZ_FORCEINLINE float perlin_sample_y0(const PNoise *p, int x, int z,
                                     float rx, float rz) {
    int xq = x & 0xFF, zq = z & 0xFF;
    int x0 = p->perm[xq], x1 = p->perm[(xq + 1) & 0xFF];
    int y = p->fy0;
    int xy00 = p->perm[x0 + y], xy01 = p->perm[x0 + y + 1];
    int xy10 = p->perm[x1 + y], xy11 = p->perm[x1 + y + 1];
    int h000 = p->perm[xy00 + zq], h100 = p->perm[xy10 + zq];
    int h010 = p->perm[xy01 + zq], h110 = p->perm[xy11 + zq];
    int h001 = p->perm[xy00 + zq + 1], h101 = p->perm[xy10 + zq + 1];
    int h011 = p->perm[xy01 + zq + 1], h111 = p->perm[xy11 + zq + 1];
    float ax = fsmoothstep(rx), az = fsmoothstep(rz);
    /* Same expression tree as flerp3(ax, p->ay0, az, d000..d111), pair by pair. */
    int i0 = h000 & 15, i1 = h100 & 15;
    float d0 = grad_dot_y0(GRAD[i0][0], p->gy0[i0], GRAD[i0][2], rx, rz);
    float d1 = grad_dot_y0(GRAD[i1][0], p->gy0[i1], GRAD[i1][2], rx - 1.0f, rz);
    float a0 = d0 + ax * (d1 - d0);
    i0 = h010 & 15; i1 = h110 & 15;
    d0 = grad_dot_y0(GRAD[i0][0], p->gy1[i0], GRAD[i0][2], rx, rz);
    d1 = grad_dot_y0(GRAD[i1][0], p->gy1[i1], GRAD[i1][2], rx - 1.0f, rz);
    float a1 = d0 + ax * (d1 - d0);
    float b0 = a0 + p->ay0 * (a1 - a0);
    i0 = h001 & 15; i1 = h101 & 15;
    d0 = grad_dot_y0(GRAD[i0][0], p->gy0[i0], GRAD[i0][2], rx, rz - 1.0f);
    d1 = grad_dot_y0(GRAD[i1][0], p->gy0[i1], GRAD[i1][2], rx - 1.0f, rz - 1.0f);
    a0 = d0 + ax * (d1 - d0);
    i0 = h011 & 15; i1 = h111 & 15;
    d0 = grad_dot_y0(GRAD[i0][0], p->gy1[i0], GRAD[i0][2], rx, rz - 1.0f);
    d1 = grad_dot_y0(GRAD[i1][0], p->gy1[i1], GRAD[i1][2], rx - 1.0f, rz - 1.0f);
    a1 = d0 + ax * (d1 - d0);
    float b1 = a0 + p->ay0 * (a1 - a0);
    return b0 + az * (b1 - b0);
}

/* perlin_get() for an exact y == 0.0: y = wrap263(0)+oy = oy and fy/ry/ay are
 * the per-layer constants precomputed in perlin_init(). */
static NZ_FORCEINLINE float perlin_get_y0(const PNoise *p, double _x, double _z) {
    double x = wrap263(_x) + p->ox, z = wrap263(_z) + p->oz;
    int fx = floor263_i(x), fz = floor263_i(z);
    float rx = (float)(x - fx), rz = (float)(z - fz);
    return perlin_sample_y0(p, fx, fz, rx, rz);
}

/* z == 0.0 specialisation of perlin_sample_and_lerp. */
static NZ_FORCEINLINE float grad_dot_z0(float gx, float gy, float gz, float x, float y) {
    float t = gx * x + gy * y;
    return t + gz;
}

static NZ_FORCEINLINE float perlin_sample_z0(const PNoise *p, int x, int y,
                                     float rx, float ry) {
    int xq = x & 0xFF, yq = y & 0xFF;
    int x0 = p->perm[xq], x1 = p->perm[(xq + 1) & 0xFF];
    int xy00 = p->perm[x0 + yq], xy01 = p->perm[x0 + yq + 1];
    int xy10 = p->perm[x1 + yq], xy11 = p->perm[x1 + yq + 1];
    int fz = p->fz0;
    int h000 = p->perm[xy00 + fz], h100 = p->perm[xy10 + fz];
    int h010 = p->perm[xy01 + fz], h110 = p->perm[xy11 + fz];
    int h001 = p->perm[xy00 + fz + 1], h101 = p->perm[xy10 + fz + 1];
    int h011 = p->perm[xy01 + fz + 1], h111 = p->perm[xy11 + fz + 1];
    float ax = fsmoothstep(rx), ay = fsmoothstep(ry);
    /* Same expression tree as flerp3(ax, ay, p->az0, d000..d111), pair by pair. */
    int i0 = h000 & 15, i1 = h100 & 15;
    float d0 = grad_dot_z0(GRAD[i0][0], GRAD[i0][1], p->gz0[i0], rx, ry);
    float d1 = grad_dot_z0(GRAD[i1][0], GRAD[i1][1], p->gz0[i1], rx - 1.0f, ry);
    float a0 = d0 + ax * (d1 - d0);
    i0 = h010 & 15; i1 = h110 & 15;
    d0 = grad_dot_z0(GRAD[i0][0], GRAD[i0][1], p->gz0[i0], rx, ry - 1.0f);
    d1 = grad_dot_z0(GRAD[i1][0], GRAD[i1][1], p->gz0[i1], rx - 1.0f, ry - 1.0f);
    float a1 = d0 + ax * (d1 - d0);
    float b0 = a0 + ay * (a1 - a0);
    i0 = h001 & 15; i1 = h101 & 15;
    d0 = grad_dot_z0(GRAD[i0][0], GRAD[i0][1], p->gz1[i0], rx, ry);
    d1 = grad_dot_z0(GRAD[i1][0], GRAD[i1][1], p->gz1[i1], rx - 1.0f, ry);
    a0 = d0 + ax * (d1 - d0);
    i0 = h011 & 15; i1 = h111 & 15;
    d0 = grad_dot_z0(GRAD[i0][0], GRAD[i0][1], p->gz1[i0], rx, ry - 1.0f);
    d1 = grad_dot_z0(GRAD[i1][0], GRAD[i1][1], p->gz1[i1], rx - 1.0f, ry - 1.0f);
    a1 = d0 + ax * (d1 - d0);
    float b1 = a0 + ay * (a1 - a0);
    return b0 + p->az0 * (b1 - b0);
}

static NZ_FORCEINLINE float perlin_get_z0(const PNoise *p, double _x, double _y) {
    double x = wrap263(_x) + p->ox, y = wrap263(_y) + p->oy;
    int fx = floor263_i(x), fy = floor263_i(y);
    float rx = (float)(x - fx), ry = (float)(y - fy);
    return perlin_sample_z0(p, fx, fy, rx, ry);
}

/* PerlinNoise.addToVolume for a single block: dotXz + gy*ry, alphaY from raw relative y. */
static NZ_FORCEINLINE float perlin_vol(const PNoise *p, int bx, int by, int bz,
                        double xzScale, double yScale, float amp) {
    double z = wrap263((double)bz * xzScale) + p->oz;
    int fz = floor263_i(z); float rz = (float)(z - fz); float az = fsmoothstep(rz);
    double x = wrap263((double)bx * xzScale) + p->ox;
    int fx = floor263_i(x); float rx = (float)(x - fx); float ax = fsmoothstep(rx);
    double y = wrap263((double)by * yScale) + p->oy;
    int fy = floor263_i(y); float ry = (float)(y - fy); float ay = fsmoothstep(ry);

    int xq = fx & 0xFF, yq = fy & 0xFF, zq = fz & 0xFF;
    int x0 = p->perm[xq], x1 = p->perm[(xq + 1) & 0xFF];
    int xy00 = p->perm[x0 + yq], xy01 = p->perm[x0 + yq + 1];
    int xy10 = p->perm[x1 + yq], xy11 = p->perm[x1 + yq + 1];
    int h000 = p->perm[xy00 + zq], h100 = p->perm[xy10 + zq];
    int h010 = p->perm[xy01 + zq], h110 = p->perm[xy11 + zq];
    int h001 = p->perm[xy00 + zq + 1], h101 = p->perm[xy10 + zq + 1];
    int h011 = p->perm[xy01 + zq + 1], h111 = p->perm[xy11 + zq + 1];
    /* flerp3(ax, ay, az, d000..d111) evaluated pair by pair (same tree). */
    int i0 = h000 & 15, i1 = h100 & 15;
    float d0 = grad_dot_xz(h000, rx, rz) + (float)GRAD[i0][1] * ry;
    float d1 = grad_dot_xz(h100, rx - 1.0f, rz) + (float)GRAD[i1][1] * ry;
    float a0 = d0 + ax * (d1 - d0);
    i0 = h010 & 15; i1 = h110 & 15;
    d0 = grad_dot_xz(h010, rx, rz) + (float)GRAD[i0][1] * (ry - 1.0f);
    d1 = grad_dot_xz(h110, rx - 1.0f, rz) + (float)GRAD[i1][1] * (ry - 1.0f);
    float a1 = d0 + ax * (d1 - d0);
    float b0 = a0 + ay * (a1 - a0);
    i0 = h001 & 15; i1 = h101 & 15;
    d0 = grad_dot_xz(h001, rx, rz - 1.0f) + (float)GRAD[i0][1] * ry;
    d1 = grad_dot_xz(h101, rx - 1.0f, rz - 1.0f) + (float)GRAD[i1][1] * ry;
    a0 = d0 + ax * (d1 - d0);
    i0 = h011 & 15; i1 = h111 & 15;
    d0 = grad_dot_xz(h011, rx, rz - 1.0f) + (float)GRAD[i0][1] * (ry - 1.0f);
    d1 = grad_dot_xz(h111, rx - 1.0f, rz - 1.0f) + (float)GRAD[i1][1] * (ry - 1.0f);
    a1 = d0 + ax * (d1 - d0);
    float b1 = a0 + ay * (a1 - a0);
    return amp * (b0 + az * (b1 - b0));
}

/* ---------------- SmearedPerlinNoise (BlendedNoise only) ---------------- */
static NZ_FORCEINLINE double compute_fudge_y(double originalY, double relativeY, double fudgeYScale) {
    double limit;
    if (originalY >= 0.0 && originalY < relativeY) limit = originalY; else limit = relativeY;
    return floor263(limit / fudgeYScale + 1.0e-7f) * fudgeYScale;
}

static NZ_FORCEINLINE float smeared_get(const PNoise *p, double fudgeYScale, double _x, double _y, double _z) {
    double x = wrap263(_x) + p->ox, y = wrap263(_y) + p->oy, z = wrap263(_z) + p->oz;
    int fx = floor263_i(x), fy = floor263_i(y), fz = floor263_i(z);
    float rx = (float)(x - fx), rz = (float)(z - fz);
    double ryD = y - fy;
    float fudged = (float)(ryD - compute_fudge_y(_y, ryD, fudgeYScale));
    return perlin_sample_and_lerp(p, fx, fy, fz, rx, fudged, rz, (float)ryD);
}

static NZ_FORCEINLINE float smeared_vol(const PNoise *p, double fudgeYScale, int bx, int by, int bz,
                         double xzScale, double yScale, float amp) {
    double z = wrap263((double)bz * xzScale) + p->oz;
    int fz = floor263_i(z); float rz = (float)(z - fz); float az = fsmoothstep(rz);
    double x = wrap263((double)bx * xzScale) + p->ox;
    int fx = floor263_i(x); float rx = (float)(x - fx); float ax = fsmoothstep(rx);
    double originalY = (double)by * yScale;
    double y = wrap263(originalY) + p->oy;
    int fy = floor263_i(y);
    double ryD = y - fy;
    float ry = (float)ryD;
    float ay = fsmoothstep(ry);
    float fudged = (float)(ryD - compute_fudge_y(originalY, ryD, fudgeYScale));

    int xq = fx & 0xFF, yq = fy & 0xFF, zq = fz & 0xFF;
    int x0 = p->perm[xq], x1 = p->perm[(xq + 1) & 0xFF];
    int xy00 = p->perm[x0 + yq], xy01 = p->perm[x0 + yq + 1];
    int xy10 = p->perm[x1 + yq], xy11 = p->perm[x1 + yq + 1];
    int h000 = p->perm[xy00 + zq], h100 = p->perm[xy10 + zq];
    int h010 = p->perm[xy01 + zq], h110 = p->perm[xy11 + zq];
    int h001 = p->perm[xy00 + zq + 1], h101 = p->perm[xy10 + zq + 1];
    int h011 = p->perm[xy01 + zq + 1], h111 = p->perm[xy11 + zq + 1];
    int i0 = h000 & 15, i1 = h100 & 15;
    float d0 = grad_dot_xz(h000, rx, rz) + (float)GRAD[i0][1] * fudged;
    float d1 = grad_dot_xz(h100, rx - 1.0f, rz) + (float)GRAD[i1][1] * fudged;
    float a0 = d0 + ax * (d1 - d0);
    i0 = h010 & 15; i1 = h110 & 15;
    d0 = grad_dot_xz(h010, rx, rz) + (float)GRAD[i0][1] * (fudged - 1.0f);
    d1 = grad_dot_xz(h110, rx - 1.0f, rz) + (float)GRAD[i1][1] * (fudged - 1.0f);
    float a1 = d0 + ax * (d1 - d0);
    float b0 = a0 + ay * (a1 - a0);
    i0 = h001 & 15; i1 = h101 & 15;
    d0 = grad_dot_xz(h001, rx, rz - 1.0f) + (float)GRAD[i0][1] * fudged;
    d1 = grad_dot_xz(h101, rx - 1.0f, rz - 1.0f) + (float)GRAD[i1][1] * fudged;
    a0 = d0 + ax * (d1 - d0);
    i0 = h011 & 15; i1 = h111 & 15;
    d0 = grad_dot_xz(h011, rx, rz - 1.0f) + (float)GRAD[i0][1] * (fudged - 1.0f);
    d1 = grad_dot_xz(h111, rx - 1.0f, rz - 1.0f) + (float)GRAD[i1][1] * (fudged - 1.0f);
    a1 = d0 + ax * (d1 - d0);
    float b1 = a0 + ay * (a1 - a0);
    return amp * (b0 + az * (b1 - b0));
}

/* ---------------- NormalNoise -> NoiseStack ---------------- */
#define NZ_MAX_LAYERS 64
typedef struct {
    PNoise first, second;
    double freq;
    float vf;
} NZLayer;
typedef struct { int n; NZLayer l[NZ_MAX_LAYERS]; int state; } NZNoise; /* state 0=uninit 1=ready */

#define NZ_MAX_NOISES 96
static WF_J263_TLS NZNoise g_nz[NZ_MAX_NOISES];
static WF_J263_TLS const char *g_nz_names[NZ_MAX_NOISES];
static WF_J263_TLS int g_nz_count = 0;
static WF_J263_TLS xoroshiro_t g_pos_factory; /* XoroshiroPositionalRandomFactory state (lo, hi) */
static WF_J263_TLS uint64_t g_nz_seed = 0;
static WF_J263_TLS int g_nz_seed_valid = 0;
static WF_J263_TLS int g_blended_ready = 0;
static WF_J263_TLS unsigned g_nz_gen = 1;

/* Small thread-local lookup cache for get_nz().  The fast climate gate calls
 * nz263_get() with the same handful of literal ids millions of times; walking
 * g_nz_names with strcmp on every call was measurable overhead.  Entries are
 * keyed by the canonical table id (d->id) and verified with strcmp, so callers
 * passing temporary strings are safe, and unknown ids still take the original
 * scan + stderr path.  Cleared whenever nz263_init() rebuilds the table. */
#define NZ_LOOKUP_SLOTS 256
typedef struct { const char *name; NZNoise *nn; } NZLookupEntry;
static WF_J263_TLS NZLookupEntry g_nz_lookup[NZ_LOOKUP_SLOTS];

static inline unsigned nz_lookup_hash(const char *s) {
    unsigned h = 2166136261u;
    while (*s) { h ^= (unsigned char)*s++; h *= 16777619u; }
    return h;
}

void nz263_init(uint64_t seed) {
    /* NormalNoise objects only depend on the seed and are read-only after
     * creation.  Search paths create/destroy a context per candidate and also
     * call d263_init per chunk; resetting this cache on every same-seed init
     * rebuilt all Perlin permutation tables repeatedly.  Keep the cache for
     * repeated initialisation with the same seed. */
    if (g_nz_seed_valid && g_nz_seed == seed) return;
    xoroshiro_t root;
    lysh_xr_init(&root, seed);
    g_pos_factory.lo = lysh_xr_next_long(&root);
    g_pos_factory.hi = lysh_xr_next_long(&root);
    memset(g_nz, 0, sizeof(g_nz));
    memset(g_nz_lookup, 0, sizeof(g_nz_lookup));
    g_nz_count = 0;
    /* Invalidate handles/ids resolved before this rebuild. */
    if (++g_nz_gen == 0) g_nz_gen = 1;
    /* The BlendedNoise octave stacks also derive from the seed; invalidate
     * them so a different seed in the same thread rebuilds them (the export
     * in nz263_export_blended and the CPU blended263_* getters share this). */
    g_blended_ready = 0;
    g_nz_seed = seed;
    g_nz_seed_valid = 1;
}

void nz263_get_root_factory(uint64_t *lo, uint64_t *hi) { *lo = g_pos_factory.lo; *hi = g_pos_factory.hi; }

static const nz_def *find_def(const char *id) {
    for (int i = 0; i < NZ_TABLE_N; i++) if (strcmp(NZ_TABLE[i].id, id) == 0) return &NZ_TABLE[i];
    return NULL;
}

static NZNoise *get_nz(const char *id) {
    NZLookupEntry *ce = &g_nz_lookup[nz_lookup_hash(id) & (NZ_LOOKUP_SLOTS - 1)];
    if (ce->name && strcmp(ce->name, id) == 0) return ce->nn;
    for (int i = 0; i < g_nz_count; i++) if (strcmp(g_nz_names[i], id) == 0) {
        ce->name = g_nz_names[i];
        ce->nn = &g_nz[i];
        return &g_nz[i];
    }
    const nz_def *d = find_def(id);
    if (!d) { fprintf(stderr, "noise263: unknown noise %s\n", id); return NULL; }
    if (g_nz_count >= NZ_MAX_NOISES) return NULL;
    int slot = g_nz_count++;
    g_nz_names[slot] = d->id;
    NZNoise *nn = &g_nz[slot];
    if (d->n > NZ_MAX_LAYERS / 2) { fprintf(stderr, "noise263: too many octaves %s\n", id); return NULL; }

    /* NormalNoise.create(pos.fromHashOf(identifier)) */
    char full[128];
    snprintf(full, sizeof(full), "minecraft:%s", id);
    xoroshiro_t nr;
    lysh_xr_create_random(&nr, &g_pos_factory, full);
    xoroshiro_t firstFac, secondFac;
    firstFac.lo = lysh_xr_next_long(&nr); firstFac.hi = lysh_xr_next_long(&nr);
    secondFac.lo = lysh_xr_next_long(&nr); secondFac.hi = lysh_xr_next_long(&nr);

    for (int k = 0; k < d->n; k++) {
        const nz_octave_def *o = &d->octs[k];
        char seedName[48];
        snprintf(seedName, sizeof(seedName), "octave_%d", o->octave);
        xoroshiro_t pr;
        lysh_xr_create_random(&pr, &firstFac, seedName);
        perlin_init(&nn->l[k].first, &pr);
        lysh_xr_create_random(&pr, &secondFac, seedName);
        perlin_init(&nn->l[k].second, &pr);
        nn->l[k].freq = o->freq;
        nn->l[k].vf = o->vf;
    }
    nn->n = d->n;
    nn->state = 1;
    ce->name = d->id;
    ce->nn = nn;
    return nn;
}

int nz263_export_layers(const char *id, int maxLayers, unsigned char *perm,
                        double *off, double *freq, float *vf) {
    NZNoise *nn = get_nz(id);
    if (!nn || nn->n > maxLayers) return -1;
    for (int k = 0; k < nn->n; k++) {
        memcpy(perm + (k * 2 + 0) * 256, nn->l[k].first.perm, 256);
        memcpy(perm + (k * 2 + 1) * 256, nn->l[k].second.perm, 256);
        off[(k * 2 + 0) * 3 + 0] = nn->l[k].first.ox;
        off[(k * 2 + 0) * 3 + 1] = nn->l[k].first.oy;
        off[(k * 2 + 0) * 3 + 2] = nn->l[k].first.oz;
        off[(k * 2 + 1) * 3 + 0] = nn->l[k].second.ox;
        off[(k * 2 + 1) * 3 + 1] = nn->l[k].second.oy;
        off[(k * 2 + 1) * 3 + 2] = nn->l[k].second.oz;
        freq[k] = nn->l[k].freq;
        vf[k] = nn->l[k].vf;
    }
    return nn->n;
}

float nz263_get(const char *id, double x, double y, double z) {
    NZNoise *nn = get_nz(id);
    if (!nn) return 0.0f;
    float value = 0.0f;
    for (int k = 0; k < nn->n; k++) {
        double f = nn->l[k].freq;
        value += nn->l[k].vf * perlin_get(&nn->l[k].first, x * f, y * f, z * f);
        double f2 = f * NZ_INPUT_FACTOR;
        value += nn->l[k].vf * perlin_get(&nn->l[k].second, x * f2, y * f2, z * f2);
    }
    return value;
}

const void *nz263_handle(const char *id) { return (const void *)get_nz(id); }

unsigned nz263_generation(void) { return g_nz_gen; }

/* y == 0.0 evaluation for a pre-resolved handle: identical expression order to
 * nz263_get(id, x, 0.0, z) (which passes x*f, 0.0, z*f to perlin_get). */
float nz263_get_xz_h(const void *handle, double x, double z) {
    const NZNoise *nn = (const NZNoise *)handle;
    if (!nn) return 0.0f;
    float value = 0.0f;
    for (int k = 0; k < nn->n; k++) {
        double f = nn->l[k].freq;
        value += nn->l[k].vf * perlin_get_y0(&nn->l[k].first, x * f, z * f);
        double f2 = f * NZ_INPUT_FACTOR;
        value += nn->l[k].vf * perlin_get_y0(&nn->l[k].second, x * f2, z * f2);
    }
    return value;
}

/* Sound partial-sum gate for nz263_get_xz_h(handle, x, z) against [lo, hi].
 *
 * Each layer k contributes vf_k * (p1 + p2) where p1/p2 are y==0 Perlin
 * samples.  A y==0 / z==0 Perlin sample is a convex combination (smoothstep
 * weights) of the eight corner dots g.(r-c), r,c in [0,1]^3, with |g.(r-c)|
 * <= max(|dx|+|dy|, |dx|+|dz|, |dy|+|dz|) (GRAD contains all 12 sign patterns
 * of the weight-2 gradients).  Maximising that convex bound over r in [0,1]^3
 * gives 1.0363538 (dense grid + multi-start refinement).  With B = 1.10 the
 * per-term bound |vf_k|*B has a >6% margin over the universal maximum, so
 * |remaining contribution| <= rem is sound (plus 1e-3 for float rounding).
 *
 * The layer order/accumulation is exactly nz263_get_xz_h()'s, so when no early
 * exit is taken the final value is bit-identical.  Returns 0 when the value is
 * certainly outside [lo, hi], 1 when certainly inside and the exact value was
 * computed (*valueOut set), 2 when certainly inside with remaining layers
 * skipped. */
int nz263_get_xz_gate_h(const void *handle, double x, double z, float lo, float hi,
                        float *valueOut) {
    const NZNoise *nn = (const NZNoise *)handle;
    if (!nn) return 0;
    const float B = 1.10f;
    float rem = 1e-3f;
    for (int k = 0; k < nn->n; k++) rem += 2.0f * fabsf(nn->l[k].vf) * B;
    float value = 0.0f;
    for (int k = 0; k < nn->n; k++) {
        double f = nn->l[k].freq;
        float vf = nn->l[k].vf;
        value += vf * perlin_get_y0(&nn->l[k].first, x * f, z * f);
        double f2 = f * NZ_INPUT_FACTOR;
        value += vf * perlin_get_y0(&nn->l[k].second, x * f2, z * f2);
        rem -= 2.0f * fabsf(vf) * B;
        /* One branch pair per octave (the two layers are evaluated together):
         * the bound is only useful once a full octave was added, and fewer
         * unpredictable branches keep the gate cheaper than the Perlin layers
         * it skips. */
        const float upper = value + rem, lower = value - rem;
        if (upper < lo || lower > hi) return 0;
        if (lower >= lo && upper <= hi) return 2;
    }
    *valueOut = value;
    return (value >= lo && value <= hi) ? 1 : 0;
}

/* Per-layer terms of nz263_get_xz_h() in accumulation order (each term already
 * multiplied by vf), used by the erosion early-exit calibration probe. */
int nz263_xz_layer_terms(const void *handle, double x, double z, float *out, int maxOut) {
    const NZNoise *nn = (const NZNoise *)handle;
    if (!nn) return 0;
    int m = 0;
    for (int k = 0; k < nn->n && m + 2 <= maxOut; k++) {
        double f = nn->l[k].freq;
        out[m++] = nn->l[k].vf * perlin_get_y0(&nn->l[k].first, x * f, z * f);
        double f2 = f * NZ_INPUT_FACTOR;
        out[m++] = nn->l[k].vf * perlin_get_y0(&nn->l[k].second, x * f2, z * f2);
    }
    return m;
}

/* z == 0.0 evaluation for a pre-resolved handle: identical expression order to
 * nz263_get(id, x, y, 0.0) (which passes x*f, y*f, 0.0 to perlin_get). */
float nz263_get_xy_h(const void *handle, double x, double y) {
    const NZNoise *nn = (const NZNoise *)handle;
    if (!nn) return 0.0f;
    float value = 0.0f;
    for (int k = 0; k < nn->n; k++) {
        double f = nn->l[k].freq;
        value += nn->l[k].vf * perlin_get_z0(&nn->l[k].first, x * f, y * f);
        double f2 = f * NZ_INPUT_FACTOR;
        value += nn->l[k].vf * perlin_get_z0(&nn->l[k].second, x * f2, y * f2);
    }
    return value;
}

float nz263_vol(const char *id, int bx, int by, int bz, double xzScale, double yScale, float amp) {
    NZNoise *nn = get_nz(id);
    if (!nn) return 0.0f;
    float value = 0.0f;
    for (int k = 0; k < nn->n; k++) {
        double f = nn->l[k].freq;
        float a = amp * nn->l[k].vf;
        value += perlin_vol(&nn->l[k].first, bx, by, bz, xzScale * f, yScale * f, a);
        double f2 = f * NZ_INPUT_FACTOR;
        value += perlin_vol(&nn->l[k].second, bx, by, bz, xzScale * f2, yScale * f2, a);
    }
    return value;
}

/* ---------------- BlendedNoise (old_blended_noise) ---------------- */
typedef struct { PNoise p; double freq; float amp; } BLayer;
typedef struct { int n; BLayer l[32]; } BStack;

static WF_J263_TLS BStack g_bmin, g_bmax, g_bmain;

static void build_fbm(BStack *st, xoroshiro_t *rng, int firstOctave, double smearScaleY, double valueFactor) {
    int octaves = -firstOctave + 1;
    double factor = 1.0;
    valueFactor /= pow(2.0, octaves) - 1.0;
    st->n = 0;
    for (int i = octaves - 1; i >= 0; i--) {
        BLayer *l = &st->l[st->n++];
        perlin_init(&l->p, rng);
        /* fudgeYScale is per-layer; stored implicitly by stack: we need it at eval time.
         * Stash it in a parallel global (fixed: depends on stack). */
        l->freq = factor;
        l->amp = (float)valueFactor;
        factor /= 2.0;
        valueFactor *= 2.0;
    }
}

/* fudge scales are deterministic per stack; recompute from layer index at eval time. */
static WF_J263_TLS double g_min_fudge0, g_max_fudge0, g_main_fudge0;
static WF_J263_TLS double g_min_fudge_step = 2.0, g_max_fudge_step = 2.0, g_main_fudge_step = 2.0;

static void build_fbm2(BStack *st, xoroshiro_t *rng, int firstOctave, double smearScaleY, double valueFactor, double *fudgeOut) {
    int octaves = -firstOctave + 1;
    double factor = 1.0;
    valueFactor /= pow(2.0, octaves) - 1.0;
    st->n = 0;
    for (int i = octaves - 1; i >= 0; i--) {
        BLayer *l = &st->l[st->n++];
        perlin_init(&l->p, rng);
        fudgeOut[st->n - 1] = smearScaleY * factor;
        l->freq = factor;
        l->amp = (float)valueFactor;
        factor /= 2.0;
        valueFactor *= 2.0;
    }
}

static WF_J263_TLS double g_min_fudge[32], g_max_fudge[32], g_main_fudge[32];

static void blended_init(void) {
    if (g_blended_ready) return;
    xoroshiro_t nr;
    lysh_xr_create_random(&nr, &g_pos_factory, "minecraft:terrain");
    double xzMult = 684.412 * 0.25;      /* xzMultiplier */
    double yMult = 684.412 * 0.125;      /* yMultiplier */
    double limitSmear = yMult * 8.0;      /* yMultiplier * smearScaleMultiplier */
    double mainSmear = limitSmear / 160.0;
    build_fbm2(&g_bmin, &nr, -15, limitSmear, 0.99998474, g_min_fudge);
    build_fbm2(&g_bmax, &nr, -15, limitSmear, 0.99998474, g_max_fudge);
    build_fbm2(&g_bmain, &nr, -7, mainSmear, 12.75, g_main_fudge);
    g_min_fudge0 = g_max_fudge0 = g_main_fudge0 = 0;
    (void)g_min_fudge0; (void)g_max_fudge0; (void)g_main_fudge0;
    (void)g_min_fudge_step; (void)g_max_fudge_step; (void)g_main_fudge_step;
    g_blended_ready = 1;
}

static NZ_FORCEINLINE float stack_get(const BStack *st, const double *fudge, double x, double y, double z) {
    float v = 0.0f;
    for (int i = 0; i < st->n; i++) {
        double f = st->l[i].freq;
        v += st->l[i].amp * smeared_get(&st->l[i].p, fudge[i], x * f, y * f, z * f);
    }
    return v;
}
static NZ_FORCEINLINE float stack_vol(const BStack *st, const double *fudge, int bx, int by, int bz,
                       double xzScale, double yScale) {
    float v = 0.0f;
    for (int i = 0; i < st->n; i++) {
        double f = st->l[i].freq;
        v += smeared_vol(&st->l[i].p, fudge[i], bx, by, bz, xzScale * f, yScale * f, 1.0f * st->l[i].amp);
    }
    return v;
}

static inline float blend_combine(float mainV, float minV, float maxV) {
    float choice = mainV + 0.5f;
    if (choice < 0.0f) choice = 0.0f; else if (choice > 1.0f) choice = 1.0f;
    if (choice == 0.0f) return minV;
    if (choice == 1.0f) return maxV;
    return minV + choice * (maxV - minV);
}

float blended263_get(int bx, int by, int bz) {
    blended_init();
    double xzMult = 684.412 * 0.25, yMult = 684.412 * 0.125;
    double x = (double)bx * xzMult, y = (double)by * yMult, z = (double)bz * xzMult;
    float minV = stack_get(&g_bmin, g_min_fudge, x, y, z);
    float maxV = stack_get(&g_bmax, g_max_fudge, x, y, z);
    float mainV = stack_get(&g_bmain, g_main_fudge, x * (1.0 / 80.0), y * (1.0 / 160.0), z * (1.0 / 80.0));
    return blend_combine(mainV, minV, maxV);
}

float blended263_vol(int bx, int by, int bz) {
    blended_init();
    double xzMult = 684.412 * 0.25, yMult = 684.412 * 0.125;
    float minV = stack_vol(&g_bmin, g_min_fudge, bx, by, bz, xzMult, yMult);
    float maxV = stack_vol(&g_bmax, g_max_fudge, bx, by, bz, xzMult, yMult);
    float mainV = stack_vol(&g_bmain, g_main_fudge, bx, by, bz, xzMult / 80.0, yMult / 160.0);
    return blend_combine(mainV, minV, maxV);
}

int nz263_export_blended(uint64_t seed, int maxLayers, int *stackStart,
                         int *stackCount, unsigned char *perm, double *off,
                         double *freq, float *amp, double *fudge) {
    nz263_init(seed);
    blended_init();
    const BStack *st[3] = {&g_bmin, &g_bmax, &g_bmain};
    const double *fu[3] = {g_min_fudge, g_max_fudge, g_main_fudge};
    int idx = 0;
    for (int s = 0; s < 3; ++s) {
        stackStart[s] = idx;
        stackCount[s] = st[s]->n;
        for (int i = 0; i < st[s]->n; ++i) {
            if (idx >= maxLayers) return -1;
            const BLayer *l = &st[s]->l[i];
            memcpy(perm + (size_t)idx * 256, l->p.perm, 256);
            off[(size_t)idx * 3 + 0] = l->p.ox;
            off[(size_t)idx * 3 + 1] = l->p.oy;
            off[(size_t)idx * 3 + 2] = l->p.oz;
            freq[idx] = l->freq;
            amp[idx] = l->amp;
            fudge[idx] = fu[s][i];
            ++idx;
        }
    }
    return idx;
}
