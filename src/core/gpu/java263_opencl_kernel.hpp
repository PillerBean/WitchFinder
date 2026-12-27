// Auto-generated OpenCL kernel source for the Java 26.x fast GPU prefilter.
#pragma once
static const char kJava263OpenClKernelSource[] = R"WFOCL(
// Auto-generated from _scratch GPU prototype: trimmed production kernels.
#define MAXL 9
#define NZ_INPUT_FACTOR 1.0181268882175227

__constant float4 GRAD4[16] = {
    {1.0f,1.0f,0.0f,0.0f},{-1.0f,1.0f,0.0f,0.0f},{1.0f,-1.0f,0.0f,0.0f},{-1.0f,-1.0f,0.0f,0.0f},
    {1.0f,0.0f,1.0f,0.0f},{-1.0f,0.0f,1.0f,0.0f},{1.0f,0.0f,-1.0f,0.0f},{-1.0f,0.0f,-1.0f,0.0f},
    {0.0f,1.0f,1.0f,0.0f},{0.0f,-1.0f,1.0f,0.0f},{0.0f,1.0f,-1.0f,0.0f},{0.0f,-1.0f,-1.0f,0.0f},
    {1.0f,1.0f,0.0f,0.0f},{0.0f,-1.0f,1.0f,0.0f},{-1.0f,1.0f,0.0f,0.0f},{0.0f,-1.0f,-1.0f,0.0f}
};

static inline float flerp(float a, float p0, float p1) { return p0 + a * (p1 - p0); }
static inline float flerp2(float a1, float a2, float x00, float x10, float x01, float x11) {
    return flerp(a2, flerp(a1, x00, x10), flerp(a1, x01, x11));
}
static inline float flerp3(float a1, float a2, float a3,
                    float x000, float x100, float x010, float x110,
                    float x001, float x101, float x011, float x111) {
    return flerp(a3, flerp2(a1, a2, x000, x100, x010, x110),
                     flerp2(a1, a2, x001, x101, x011, x111));
}
static inline float fsmoothstep(float x) { return x * x * x * (x * (x * 6.0f - 15.0f) + 10.0f); }

static inline float grad_dot(int hash, float x, float y, float z) {
    float4 g = GRAD4[hash & 15];
    float t = g.x * x + g.y * y;
    return t + g.z * z;
}

/* v0.5.12: the GradientNoise.wrap() selects are dead in the fast screen.
 * Inside the ±30M world border the largest entrance coordinate is
 * |bx|*0.75*max_cave_freq <= 22.5M*0.0318 < 1e6 (and the unused double
 * swamp-tree helpers stay below 3.75M), far inside halfWrap=16,777,216, so
 * wrap() would always return its input.  Dropping the three select chains
 * (and their divide/floor fallback) removes ~7% of screenEntrance. */
static inline float perlin_get(__global const uchar *perm, __global const double *off,
                        int base, double _x, double _y, double _z) {
    double x = _x + off[base * 3 + 0];
    double y = _y + off[base * 3 + 1];
    double z = _z + off[base * 3 + 2];
    int fx = (int)floor(x), fy = (int)floor(y), fz = (int)floor(z);
    float rx = (float)(x - (double)fx);
    float ry = (float)(y - (double)fy);
    float rz = (float)(z - (double)fz);
    __global const uchar *p = perm + base * 256;
    int x0 = p[fx & 255], x1 = p[(fx + 1) & 255];
    int xy00 = p[(x0 + fy) & 255], xy01 = p[(x0 + fy + 1) & 255];
    int xy10 = p[(x1 + fy) & 255], xy11 = p[(x1 + fy + 1) & 255];
    float d000 = grad_dot(p[(xy00 + fz) & 255], rx, ry, rz);
    float d100 = grad_dot(p[(xy10 + fz) & 255], rx - 1.0f, ry, rz);
    float d010 = grad_dot(p[(xy01 + fz) & 255], rx, ry - 1.0f, rz);
    float d110 = grad_dot(p[(xy11 + fz) & 255], rx - 1.0f, ry - 1.0f, rz);
    float d001 = grad_dot(p[(xy00 + fz + 1) & 255], rx, ry, rz - 1.0f);
    float d101 = grad_dot(p[(xy10 + fz + 1) & 255], rx - 1.0f, ry, rz - 1.0f);
    float d011 = grad_dot(p[(xy01 + fz + 1) & 255], rx, ry - 1.0f, rz - 1.0f);
    float d111 = grad_dot(p[(xy11 + fz + 1) & 255], rx - 1.0f, ry - 1.0f, rz - 1.0f);
    float ax = fsmoothstep(rx), ay = fsmoothstep(ry), az = fsmoothstep(rz);
    return flerp3(ax, ay, az, d000, d100, d010, d110, d001, d101, d011, d111);
}

static inline float nz_get(__global const uchar *perm, __global const double *off,
                    __global const double *freq, __global const float *vf,
                    __global const int *counts, int ni,
                    double x, double y, double z) {
    float value = 0.0f;
    int n = counts[ni];
    for (int k = 0; k < n; k++) {
        int base = (ni * MAXL + k) * 2;
        double f = freq[ni * MAXL + k];
        float v = vf[ni * MAXL + k];
        value += v * perlin_get(perm, off, base, x * f, y * f, z * f);
        double f2 = f * NZ_INPUT_FACTOR;
        value += v * perlin_get(perm, off, base + 1, x * f2, y * f2, z * f2);
    }
    return value;
}

// Float32 fast-prefilter path (v0.5.4).  The fast tier is lossy by design;
// using float coordinates/perlin for the swamp screen roughly doubles GPU
// throughput.  Strict stages (PSL/RTree/density) keep their exact double/
// bitwise implementations and are not affected.  Note szf's offset noise is
// a 3-D call with y = bx * 0.25 (not zero) -- preserving that was essential
// to keep the known target/refs.
static inline float perlin3_get(__global const uchar *perm, __global const float *off,
                                int base, float _x, float _y, float _z) {
    float x = _x + off[base * 3 + 0];
    float y = _y + off[base * 3 + 1];
    float z = _z + off[base * 3 + 2];
    int fx = (int)floor(x), fy = (int)floor(y), fz = (int)floor(z);
    float rx = x - (float)fx;
    float ry = y - (float)fy;
    float rz = z - (float)fz;
    __global const uchar *p = perm + base * 256;
    int x0 = p[fx & 255], x1 = p[(fx + 1) & 255];
    int xy00 = p[(x0 + fy) & 255], xy01 = p[(x0 + fy + 1) & 255];
    int xy10 = p[(x1 + fy) & 255], xy11 = p[(x1 + fy + 1) & 255];
    float d000 = grad_dot(p[(xy00 + fz) & 255], rx, ry, rz);
    float d100 = grad_dot(p[(xy10 + fz) & 255], rx - 1.0f, ry, rz);
    float d010 = grad_dot(p[(xy01 + fz) & 255], rx, ry - 1.0f, rz);
    float d110 = grad_dot(p[(xy11 + fz) & 255], rx - 1.0f, ry - 1.0f, rz);
    float d001 = grad_dot(p[(xy00 + fz + 1) & 255], rx, ry, rz - 1.0f);
    float d101 = grad_dot(p[(xy10 + fz + 1) & 255], rx - 1.0f, ry, rz - 1.0f);
    float d011 = grad_dot(p[(xy01 + fz + 1) & 255], rx, ry - 1.0f, rz - 1.0f);
    float d111 = grad_dot(p[(xy11 + fz + 1) & 255], rx - 1.0f, ry - 1.0f, rz - 1.0f);
    float ax = fsmoothstep(rx), ay = fsmoothstep(ry), az = fsmoothstep(rz);
    return flerp3(ax, ay, az, d000, d100, d010, d110, d001, d101, d011, d111);
}

static inline float nz3_get(__global const uchar *perm, __global const float *off,
                    __global const float *freq2, __global const float *vf,
                    __global const int *counts, int ni,
                    float x, float y, float z) {
    float value = 0.0f;
    int n = counts[ni];
    for (int k = 0; k < n; k++) {
        const int fi = ni * MAXL + k;
        int base = fi * 2;
        // freq2 holds (f, f2) float pairs precomputed on the host; f2 is
        // exactly f * (float)NZ_INPUT_FACTOR, so the f32 result is identical.
        float f = freq2[fi * 2 + 0];
        float f2 = freq2[fi * 2 + 1];
        float v = vf[fi];
        value += v * perlin3_get(perm, off, base, x * f, y * f, z * f);
        value += v * perlin3_get(perm, off, base + 1, x * f2, y * f2, z * f2);
    }
    return value;
}

static inline float erosion_at(__global const uchar *perm, __global const double *off,
                        __global const double *freq, __global const float *vf,
                        __global const int *counts, int cx, int cz) {
    double bx = (double)(cx * 16 + 8);
    double bz = (double)(cz * 16 + 8);
    float sxf = 4.0f * nz_get(perm, off, freq, vf, counts, 0, bx * 0.25, 0.0, bz * 0.25);
    float szf = 4.0f * nz_get(perm, off, freq, vf, counts, 0, bz * 0.25, bx * 0.25, 0.0);
    double x = bx * 0.25 + (double)sxf;
    double z = bz * 0.25 + (double)szf;
    return nz_get(perm, off, freq, vf, counts, 4, x, 0.0, z);
}

/* Erosion with sound partial-sum early exit.  Each NormalNoise layer k adds
 * v_k * (perlin1 + perlin2).  For the actual gradient table / smoothstep
 * interpolation, |perlin1+perlin2| <= 0.88 over 20M samples (max 1.012 each);
 * using B = 0.95 gives |layer contribution| <= 2*|v_k|*B, about 7% margin.
 * If the partial sum plus the remaining absolute bound cannot reach the
 * erosion gate [0.54995, eroMax], reject; if the whole interval is already
 * inside [0.55, eroMax], the exact root test is guaranteed to pass, so the
 * remaining layers can be skipped.  Layers run from largest weight (0.717)
 * to smallest (0.045).  The tree only tests erosion against the root
 * threshold, so returning 0.8 for an early-accepted interval is equivalent.
 * `eroMax` is 1.30 for the default climate (the CPU fast gate's upper bound);
 * LargeBiomes passes a very wide upper bound because the swamp tree only
 * requires erosion > 0.54995 and large-biome erosion is not capped at 1.30.
 * Returns 1 when the candidate may pass (full value stored in *ero); the
 * caller still applies the exact tree root and other climate conditions. */
static inline int erosion_gate_lazy(__global const uchar *perm,
                                    __global const float *off,
                                    __global const float *freq2,
                                    __global const float *vf,
                                    __global const int *counts,
                                    int bx, int bz, float eroMax,
                                    float *xOut, float *zOut,
                                    float *eroOut) {
    const float bxF = (float)((double)bx * 0.25);
    const float bzF = (float)((double)bz * 0.25);
    float sxf = 4.0f * nz3_get(perm, off, freq2, vf, counts, 0, bxF, 0.0f, bzF);
    float szf = 4.0f * nz3_get(perm, off, freq2, vf, counts, 0, bzF, bxF, 0.0f);
    float x = bxF + sxf;
    float z = bzF + szf;
    const int ni = 4;
    const int n = counts[ni];
    const float B = 0.95f;
    float rem = 1e-4f;
    for (int k = 0; k < n; k++) rem += 2.0f * fabs(vf[ni * MAXL + k]) * B;
    float s = 0.0f;
    for (int k = 0; k < n; k++) {
        const int fi = ni * MAXL + k;
        int base = fi * 2;
        float f = freq2[fi * 2 + 0];
        float f2 = freq2[fi * 2 + 1];
        float v = vf[fi];
        s += v * perlin3_get(perm, off, base, x * f, 0.0f, z * f);
        s += v * perlin3_get(perm, off, base + 1, x * f2, 0.0f, z * f2);
        rem -= 2.0f * fabs(v) * B;
        if (s + rem < 0.54995f || s - rem > eroMax) return 0;
        if (s - rem >= 0.55f && s + rem <= eroMax) {
            *xOut = x;
            *zOut = z;
            *eroOut = 0.8f;
            return 1;
        }
    }
    if (s > eroMax) return 0;
    *xOut = x;
    *zOut = z;
    *eroOut = s;
    return 1;
}

static inline uint next_bits(ulong *st, int bits) {
    *st = (*st * 0x5DEECE66DUL + 0xBUL) & 0xFFFFFFFFFFFFUL;
    return (uint)(*st >> (48 - bits));
}
static inline int next_int(ulong *st, int bound) {
    int u = (int)next_bits(st, 31);
    int v;
    for (;;) {
        v = u % bound;
        /* Java's `(u - v) + (bound - 1) >= 0` is 32-bit signed arithmetic that
         * wraps negative for u near INT_MAX (reject + redraw); the old
         * expression had signed-overflow UB.  u >= v >= 0: accept iff
         * u - v <= INT_MAX - (bound - 1), the exact wrap-around outcome. */
        if ((uint)u - (uint)v <= (uint)0x7FFFFFFF - (uint)(bound - 1)) break;
        u = (int)next_bits(st, 31);
    }
    return v;
}

#define SWAMP_TREE_N 17
__constant int ST_FEAT[17] = {3,-1,2,-1,0,0,-1,5,5,-1,-1,5,-1,5,-1,-1,-1};
__constant float ST_THR[17] = {5499.50000000f,0.00000000f,-1100.50000000f,0.00000000f,2000.50000000f,-4499.50000000f,0.00000000f,-4000.50000000f,-9328.00000000f,0.00000000f,0.00000000f,4000.00000000f,0.00000000f,9353.00000000f,0.00000000f,0.00000000f,0.00000000f};
__constant int ST_LEFT[17] = {1,-1,3,-1,5,6,-1,8,9,-1,-1,12,-1,14,-1,-1,-1};
__constant int ST_RIGHT[17] = {2,-1,4,-1,16,7,-1,11,10,-1,-1,13,-1,15,-1,-1,-1};
__constant int ST_LEAF[17] = {-1,0,-1,0,-1,-1,0,-1,-1,1,0,-1,1,-1,0,1,0};

static int swamp_tree_eval(const long np[6]) {
    int idx = 0;
    for (int guard = 0; guard < 32; guard++) {
        int leaf = ST_LEAF[idx];
        if (leaf >= 0) return leaf;
        int f = ST_FEAT[idx];
        if ((float)np[f] <= ST_THR[idx]) idx = ST_LEFT[idx]; else idx = ST_RIGHT[idx];
    }
    return 0;
}

/* Lazy swamp-tree evaluation: only sample the climate fields actually needed
 * along the decision path.  The union tree never uses vegetation or depth;
 * erosion is already known, continentalness is needed only for erosion >
 * 0.54995, temperature only after continentalness, and ridge only in the
 * final branch.  Results are bit-identical to swamp_tree_eval(np). */
static int swamp_tree_eval_lazy(__global const uchar *perm,
                                __global const double *off,
                                __global const double *freq,
                                __global const float *vf,
                                __global const int *counts,
                                double x, double z, float ero) {
    long temp = 0, cont = 0, ridge = 0;
    int haveTemp = 0, haveCont = 0, haveRidge = 0;
    int idx = 0;
    for (int guard = 0; guard < 32; guard++) {
        int leaf = ST_LEAF[idx];
        if (leaf >= 0) return leaf;
        int f = ST_FEAT[idx];
        float v;
        if (f == 3) {
            v = (float)(long)(ero * 10000.0f);
        } else if (f == 0) {
            if (!haveTemp) {
                temp = (long)(nz_get(perm, off, freq, vf, counts, 1, x, 0.0, z) * 10000.0f);
                haveTemp = 1;
            }
            v = (float)temp;
        } else if (f == 2) {
            if (!haveCont) {
                cont = (long)(nz_get(perm, off, freq, vf, counts, 3, x, 0.0, z) * 10000.0f);
                haveCont = 1;
            }
            v = (float)cont;
        } else if (f == 5) {
            if (!haveRidge) {
                ridge = (long)(nz_get(perm, off, freq, vf, counts, 5, x, 0.0, z) * 10000.0f);
                haveRidge = 1;
            }
            v = (float)ridge;
        } else {
            return 0;
        }
        if (v <= ST_THR[idx]) idx = ST_LEFT[idx]; else idx = ST_RIGHT[idx];
    }
    return 0;
}

/* Exact algebraic form of the 9-leaf union swamp tree, reordered by noise cost:
 *   eroQ > 5499
 *   && tempQ in [-4499, 2000]
 *   && (ridgeQ <= -9328 || ridgeQ in [-4000, 4000] || ridgeQ >= 9354)
 *   && contQ >= -1100
 * On the default 1M-region sample this order evaluates temperature on all
 * erosion survivors (58.8% pass), ridge on 43.6%, and expensive
 * continentalness (9 NormalNoise layers) only on the 27.0% that can be swamp.
 * This is ~2x fewer Perlin evaluations than the tree's node order.  The
 * v0.5.4 float32 screen (with the small ridge upper slack) is lossy like the
 * rest of the fast tier: default range 13,976 swamp vs 13,951 double, same
 * 58 entrance candidates and target; full map 183,945,393 swamp vs
 * 183,643,907, entrance 658,082 vs 657,173, hits 68/68 and all 11 refs
 * kept; oracle 320 stays 33/33. */
static int swamp_conditions_eval(__global const uchar *perm,
                                 __global const float *off,
                                 __global const float *freq2,
                                 __global const float *vf,
                                 __global const int *counts,
                                 float x, float z, float ero) {
    const long eroQ = (long)(ero * 10000.0f);
    if (eroQ <= 5499) return 0;
    const long tempQ = (long)(nz3_get(perm, off, freq2, vf, counts, 1, x, 0.0f, z) * 10000.0f);
    if (tempQ < -4499 || tempQ > 2000) return 0;
    const long ridgeQ = (long)(nz3_get(perm, off, freq2, vf, counts, 5, x, 0.0f, z) * 10000.0f);
    // Fast float32 screen: a tiny upper slack (+20 on the 10000 scale) keeps
    // the borderline full-map hit (ridge 3988) and the known target (ridge
    // -3991) inside the central interval.  Default range entrance set stays
    // identical to the double screen (58/58) and oracle 320 stays 33/33.
    if (!(ridgeQ <= -9328 || (ridgeQ >= -4000 && ridgeQ <= 4020) || ridgeQ >= 9354))
        return 0;
    const long contQ = (long)(nz3_get(perm, off, freq2, vf, counts, 3, x, 0.0f, z) * 10000.0f);
    if (contQ < -1100) return 0;
    return 1;
}



static inline float grad263_cl(int coord, int fromC, int toC, float fromV, float toV) {
    float cf = (toV - fromV) / (float)(toC - fromC);
    int rel = coord - fromC;
    if (rel < 0) rel = 0;
    if (rel > toC - fromC) rel = toC - fromC;
    return fromV + (float)rel * cf;
}

#define CL_MAXL 3
static inline float entrance_at(__global const uchar *cperm, __global const double *coff,
                                __global const double *cfreq, __global const float *cvf,
                                __global const int *ccounts, int bx, int by, int bz,
                                float passThr) {
    float ce = nz_get(cperm, coff, cfreq, cvf, ccounts, 0,
                      (double)bx * 0.75, (double)by * 0.5, (double)bz * 0.75);
    // Note: CL_MAXL must match host layer stride.  Passed noise arrays use stride CL_MAXL.
    float ce2 = (ce + 0.37f) + grad263_cl(by, -10, 30, 0.3f, 0.0f);
    // Sound shortcut: entrance_at() returns min(ce2, ent2), so when
    // ce2 <= passThr the probe passes regardless of the other six noise
    // groups (the caller rejects only e > thr).  ~3% of probes take it.
    if (ce2 <= passThr) return ce2;
    float m = nz_get(cperm, coff, cfreq, cvf, ccounts, 1, (double)bx, (double)by, (double)bz);
    float r = nz_get(cperm, coff, cfreq, cvf, ccounts, 2, (double)bx, (double)by, (double)bz);
    float rough = ((m * -0.05f) + -0.05f) * (fabs(r) + -0.4f);
    float rarity = nz_get(cperm, coff, cfreq, cvf, ccounts, 3, (double)bx * 2.0, (double)by, (double)bz * 2.0);
    const float thr3[3] = {-0.5f, 0.0f, 0.5f};
    const double sc3[4] = {1.3333333333333333, 1.0, 0.6666666666666666, 0.5};
    const float mu3[4] = {0.75f, 1.0f, 1.5f, 2.0f};
    int si = 0;
    while (si < 3 && rarity >= thr3[si]) si++;
    double sc = sc3[si];
    float s1 = nz_get(cperm, coff, cfreq, cvf, ccounts, 4,
                      (double)bx * sc, (double)by * sc, (double)bz * sc) * mu3[si];
    float s2 = nz_get(cperm, coff, cfreq, cvf, ccounts, 5,
                      (double)bx * sc, (double)by * sc, (double)bz * sc) * mu3[si];
    float mx = fabs(s1) > fabs(s2) ? fabs(s1) : fabs(s2);
    float th = nz_get(cperm, coff, cfreq, cvf, ccounts, 6, (double)bx, (double)by, (double)bz);
    float term = (th * -0.011500001f) + -0.0765f;
    float sp3 = mx + term;
    if (sp3 < -1.0f) sp3 = -1.0f;
    if (sp3 > 1.0f) sp3 = 1.0f;
    float ent2 = rough + sp3;
    return ce2 < ent2 ? ce2 : ent2;
}

kernel void swamp_indices(ulong seed, int gxMin, int gzMin, uint width, uint height,
                          __global const uchar *perm, __global const float *off,
                          __global const float *freq2, __global const float *vf,
                          __global const int *counts,
                          __global uint *outIdx, __global uint *outCount,
                          int singleSwamp, float eroMax) {
    uint ix = get_global_id(0);
    uint iz = get_global_id(1);
    if (ix >= width || iz >= height) return;
    int gx = gxMin + (int)ix;
    int gz = gzMin + (int)iz;
    ulong s = seed + (ulong)(long)gx * 341873128712UL +
              (ulong)(long)gz * 132897987541UL + 14357620UL;
    ulong st = (s ^ 0x5DEECE66DUL) & 0xFFFFFFFFFFFFUL;
    int cx = gx * 32 + next_int(&st, 24);
    int cz = gz * 32 + next_int(&st, 24);
    // SingleSwamp: the biome gate is always true, so skip the swamp climate
    // screen entirely and hand every placement candidate to the entrance pass.
    if (singleSwamp == 0) {
        float ero = 0.0f;
        float x = 0.0f, z = 0.0f;
        if (!erosion_gate_lazy(perm, off, freq2, vf, counts, cx * 16 + 8, cz * 16 + 8,
                               eroMax, &x, &z, &ero))
            return;
        if (!swamp_conditions_eval(perm, off, freq2, vf, counts, x, z, ero)) return;
    }
    uint pos = atomic_inc(outCount);
    outIdx[pos] = iz * width + ix;
}


kernel void entrance_dense_collect(ulong seed, int gxMin, int gzMin, uint width, uint n,
                                   int applyEntrance,
                                   __global const uint *idx,
                                   __global const uchar *cperm, __global const double *coff,
                                   __global const double *cfreq, __global const float *cvf,
                                   __global const int *ccounts,
                                   __global uint *outPairs, __global uint *passCount,
                                   uint pairCap) {
    uint gid = get_global_id(0);
    if (gid >= n) return;
    uint lin = idx[gid];
    uint iz = lin / width, ix = lin % width;
    int gx = gxMin + (int)ix, gz = gzMin + (int)iz;
    ulong s = seed + (ulong)(long)gx * 341873128712UL +
              (ulong)(long)gz * 132897987541UL + 14357620UL;
    ulong st = (s ^ 0x5DEECE66DUL) & 0xFFFFFFFFFFFFUL;
    int cx = gx * 32 + next_int(&st, 24);
    int cz = gz * 32 + next_int(&st, 24);
    // For y-max > -40 the high-y entrance proxy is not valid: skip it and
    // return every swamp candidate, letting CPU apply its generic final_get
    // low-Y proxy + baseheight.  For y-max <= -40 apply the tuned proxy.
    if (applyEntrance != 0) {
        ulong rs2 = (seed ^ 0x5DEECE66DUL) & 0xFFFFFFFFFFFFUL;
        ulong hiA = (ulong)(uint)next_bits(&rs2, 32);
        long loA = (long)(int)next_bits(&rs2, 32);
        ulong A = (hiA << 32) + (ulong)loA;
        ulong hiB = (ulong)(uint)next_bits(&rs2, 32);
        long loB = (long)(int)next_bits(&rs2, 32);
        ulong B = (hiB << 32) + (ulong)loB;
        ulong fseed = A * (ulong)(long)cx ^ B * (ulong)(long)cz ^ seed;
        ulong fr = (fseed ^ 0x5DEECE66DUL) & 0xFFFFFFFFFFFFUL;
        int ori = (int)(next_bits(&fr, 31) >> 29);
        int wide = (ori == 1 || ori == 3);
        int fx0 = cx * 16, fz0 = cz * 16;
        int fx1 = fx0 + (wide ? 8 : 6), fz1 = fz0 + (wide ? 6 : 8);
        int bxI = (fx0 + fx1) / 2, bzI = (fz0 + fz1) / 2;
        const int ys[5] = {40, 45, 50, 55, 60};
        const float thr[5] = {0.02181167f, 0.01153287f, -0.000595f, -0.01999721f, -0.04002222f};
        for (int q = 0; q < 5; q++) {
            float e = entrance_at(cperm, coff, cfreq, cvf, ccounts, bxI, ys[q], bzI, thr[q]);
            // Most swamp candidates already fail the y=40 probe; reject early so
            // the remaining y levels do not pay for 7 more NormalNoise samples.
            if (e > thr[q]) return;
        }
    }
    // v0.5.12: append to the persistent device candidate buffer; the host
    // only reads passCount/pairs once after all chunks (no per-chunk pair
    // readbacks).  The guard keeps an unexpected overflow from writing out of
    // bounds; the host detects passCount > pairCap and reports it.
    uint pos = atomic_inc(passCount);
    if (pos < pairCap) {
        outPairs[pos * 2 + 0] = (uint)cx;
        outPairs[pos * 2 + 1] = (uint)cz;
    }
}
)WFOCL";
