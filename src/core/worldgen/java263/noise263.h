#ifndef NOISE263_H
#define NOISE263_H

#include <stdint.h>

/* 26.3 float32 noise stack (NormalNoise = NoiseStack of PerlinNoise / SmearedPerlinNoise).
 * Two evaluation paths exist and differ in float rounding:
 *   - get : perlin_grad's dot() = (gx*x + gy*y) + gz*z
 *   - vol : addToVolume's dotXz() = gx*x + gz*z, then + gy*y   (and alpha from raw relative coords)
 * Keep both.
 */
void nz263_init(uint64_t seed);
void nz263_get_root_factory(uint64_t *lo, uint64_t *hi);

/* 26.3 (float)(nextBits(53) * 1.110223e-16f), exposed for tests. */
double nz_next_double_263(void);

/* noise.get(x,y,z) with raw coordinates (already scaled by caller). */
float nz263_get(const char *id, double x, double y, double z);
/* Noise.addToVolume for one block: noise.addToVolume(buf, 1x1x1 volume, xzScale, yScale, amp). */
float nz263_vol(const char *id, int bx, int by, int bz, double xzScale, double yScale, float amp);

/* Resolve an id once into an opaque thread-local handle (NULL for an unknown
 * id, with the same stderr diagnostic as nz263_get).  The handle is valid only
 * until nz263_init() rebuilds the noise table for a different seed;
 * nz263_generation() changes on every rebuild so callers can detect staleness
 * (same-seed init keeps the table and generation). */
const void *nz263_handle(const char *id);
unsigned nz263_generation(void);
/* nz263_get(id, x, 0.0, z) for a resolved handle, skipping the per-call id
 * lookup and the constant y=0 Perlin setup.  Bit-identical to nz263_get(). */
float nz263_get_xz_h(const void *handle, double x, double z);
/* nz263_get(id, x, y, 0.0) for a resolved handle (constant z=0 Perlin setup). */
float nz263_get_xy_h(const void *handle, double x, double y);
/* Per-layer terms of nz263_get_xz_h() in accumulation order (out[2k] = first,
 * out[2k+1] = second; each term already includes vf), for the erosion gate
 * calibration probe.  Returns the number of terms written. */
int nz263_xz_layer_terms(const void *handle, double x, double z, float *out, int maxOut);

/* Sound partial-sum gate for nz263_get_xz_h(handle, x, z) against [lo, hi].
 * Runs the layers in the same largest-first order as the full evaluation and
 * stops as soon as the bounds of the remaining layers prove the value lies
 * outside or inside the interval.  Returns 0 (certain fail), 1 (certain pass,
 * exact value stored in *valueOut) or 2 (certain pass, remaining layers
 * skipped, *valueOut untouched).  See the implementation for the bound. */
int nz263_get_xz_gate_h(const void *handle, double x, double z, float lo, float hi,
                        float *valueOut);

/* old_blended_noise (base_3d_noise) with 26.3 BlendedNoise(0.25,0.125,80,160,8). */
float blended263_get(int bx, int by, int bz);
float blended263_vol(int bx, int by, int bz);

/* Export one NormalNoise's precomputed Perlin layers for the OpenCL backend.
 * perm: maxLayers * 2 * 256 bytes (first, second); off: maxLayers * 2 * 3
 * doubles (ox, oy, oz); freq: maxLayers doubles; vf: maxLayers floats.
 * Returns the number of layers, or -1 when unknown / maxLayers too small. */
int nz263_export_layers(const char *id, int maxLayers, unsigned char *perm,
                        double *off, double *freq, float *vf);

/* Export the three BlendedNoise (old_blended_noise / base_3d_noise) octave
 * stacks for the OpenCL exact density/baseheight finalizer.  Returns the
 * number of blended layers (16 + 16 + 8 = 40 for 26.3), or -1 if maxLayers is
 * too small.  `stackStart[3]` / `stackCount[3]` describe the min/max/main
 * stacks; per-layer buffers use the same perm/off/freq/amp layout as the
 * NormalNoise export plus a per-layer fudgeYScale. */
int nz263_export_blended(uint64_t seed, int maxLayers, int *stackStart,
                         int *stackCount, unsigned char *perm, double *off,
                         double *freq, float *amp, double *fudge);

#endif
