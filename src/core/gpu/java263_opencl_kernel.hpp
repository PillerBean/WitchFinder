// Auto-generated OpenCL kernel source for the Java 26.x fast GPU prefilter.
#pragma once
static const char kJava263OpenClKernelSource[] = R"WFOCL(
// Auto-generated from _scratch GPU prototype: trimmed production kernels.
#define MAXL 9
#define NZ_INPUT_FACTOR 1.0181268882175227

__constant int GRAD[16][3] = {
    {1,1,0},{-1,1,0},{1,-1,0},{-1,-1,0},{1,0,1},{-1,0,1},{1,0,-1},{-1,0,-1},
    {0,1,1},{0,-1,1},{0,1,-1},{0,-1,-1},{1,1,0},{0,-1,1},{-1,1,0},{0,-1,-1}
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
    int h = hash & 15;
    float t = (float)GRAD[h][0] * x + (float)GRAD[h][1] * y;
    return t + (float)GRAD[h][2] * z;
}

static inline float perlin_get(__global const uchar *perm, __global const double *off,
                        int base, double _x, double _y, double _z) {
    const double halfWrap = 16777215.999999998;
    double wx = (_x >= -halfWrap && _x < halfWrap) ? _x : _x - floor(_x / 33554432.0 + 0.5) * 33554432.0;
    double wy = (_y >= -halfWrap && _y < halfWrap) ? _y : _y - floor(_y / 33554432.0 + 0.5) * 33554432.0;
    double wz = (_z >= -halfWrap && _z < halfWrap) ? _z : _z - floor(_z / 33554432.0 + 0.5) * 33554432.0;
    double x = wx + off[base * 3 + 0];
    double y = wy + off[base * 3 + 1];
    double z = wz + off[base * 3 + 2];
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

static inline uint next_bits(ulong *st, int bits) {
    *st = (*st * 0x5DEECE66DUL + 0xBUL) & 0xFFFFFFFFFFFFUL;
    return (uint)(*st >> (48 - bits));
}
static inline int next_int(ulong *st, int bound) {
    int u = (int)next_bits(st, 31);
    int v;
    for (;;) {
        v = u % bound;
        if (u - v + (bound - 1) >= 0) break;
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
                                __global const int *ccounts, int bx, int by, int bz) {
    float ce = nz_get(cperm, coff, cfreq, cvf, ccounts, 0,
                      (double)bx * 0.75, (double)by * 0.5, (double)bz * 0.75);
    // Note: CL_MAXL must match host layer stride.  Passed noise arrays use stride CL_MAXL.
    float ce2 = (ce + 0.37f) + grad263_cl(by, -10, 30, 0.3f, 0.0f);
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
                          __global const uchar *perm, __global const double *off,
                          __global const double *freq, __global const float *vf,
                          __global const int *counts,
                          __global uint *outIdx, __global uint *outCount) {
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
    double bx = (double)(cx * 16 + 8), bz = (double)(cz * 16 + 8);
    float sxf = 4.0f * nz_get(perm, off, freq, vf, counts, 0, bx * 0.25, 0.0, bz * 0.25);
    float szf = 4.0f * nz_get(perm, off, freq, vf, counts, 0, bz * 0.25, bx * 0.25, 0.0);
    double x = bx * 0.25 + (double)sxf;
    double z = bz * 0.25 + (double)szf;
    float ero = nz_get(perm, off, freq, vf, counts, 4, x, 0.0, z);
    if (ero < 0.50f || ero > 1.30f) return;
    long np[6];
    np[0] = (long)(nz_get(perm, off, freq, vf, counts, 1, x, 0.0, z) * 10000.0f);
    np[1] = (long)(nz_get(perm, off, freq, vf, counts, 2, x, 0.0, z) * 10000.0f);
    np[2] = (long)(nz_get(perm, off, freq, vf, counts, 3, x, 0.0, z) * 10000.0f);
    np[3] = (long)(ero * 10000.0f);
    np[4] = 0;
    np[5] = (long)(nz_get(perm, off, freq, vf, counts, 5, x, 0.0, z) * 10000.0f);
    if (!swamp_tree_eval(np)) return;
    uint pos = atomic_inc(outCount);
    outIdx[pos] = iz * width + ix;
}


kernel void entrance_dense_collect(ulong seed, int gxMin, int gzMin, uint width, uint n,
                                   __global const uint *idx,
                                   __global const uchar *cperm, __global const double *coff,
                                   __global const double *cfreq, __global const float *cvf,
                                   __global const int *ccounts,
                                   __global uint *outPairs, __global uint *passCount) {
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
    int ok = 1;
    for (int q = 0; q < 5; q++) {
        float e = entrance_at(cperm, coff, cfreq, cvf, ccounts, bxI, ys[q], bzI);
        if (e > thr[q]) ok = 0;
    }
    if (ok) {
        uint pos = atomic_inc(passCount);
        outPairs[pos * 2 + 0] = (uint)cx;
        outPairs[pos * 2 + 1] = (uint)cz;
    }
}
)WFOCL";
