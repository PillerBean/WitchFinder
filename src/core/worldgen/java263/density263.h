#ifndef DENSITY263_H
#define DENSITY263_H

#include <stdint.h>

/* 26.3 density functions port (float32), seed fixed at init. */
void d263_init(uint64_t seed);

/* World type selector (mirrors witchfinder::WorldGenType: 0 Default,
 * 1 LargeBiomes, 2 SingleSwamp, 3 Amplified).  Thread-local; default 0.
 * LargeBiomes uses the *_large variants of temperature/vegetation/
 * continentalness/erosion for both get and volume climate paths (ridge/
 * offset are unchanged).  SingleSwamp keeps the default climate (its gate is
 * bypassed and terrain, baseheight/HPos use the default climate).
 * Amplified keeps the DEFAULT climate/biome noises but switches the terrain
 * spline tables to 26.3 overworld_amplified/{offset,factor,jaggedness}.json and
 * uses slideOverworld(true): top gradient 304..320, bottomTarget 0.4 for both
 * preliminary_surface_level and final_density.  It flows through
 * sloped_cheese/offset/factor/jaggedness/depth/PSL/final/aquifer/height. */
void d263_set_world_type(int world_type);
int d263_world_type(void);

/* sampleValue (get) path: scalar at arbitrary block coords (bx,by,bz). */
float d263_temperature_get(int bx, int by, int bz);
float d263_vegetation_get(int bx, int by, int bz);
float d263_continents_get(int bx, int by, int bz);
float d263_erosion_get(int bx, int by, int bz);
float d263_depth_get(int bx, int by, int bz);
float d263_ridges_get(int bx, int by, int bz);
float d263_ridges_folded_get(int bx, int by, int bz);
float d263_offset_get(int bx, int by, int bz);
float d263_factor_get(int bx, int by, int bz);
float d263_jaggedness_get(int bx, int by, int bz);
float d263_sloped_cheese_get(int bx, int by, int bz);
float d263_base3d_get(int bx, int by, int bz);
float d263_psl_get(int bx, int bz);         /* upperBound get + probes get */
float d263_psl_vol(int bx, int bz);         /* upperBound sampleVolume + probes get */
float d263_chunk_surface_level_get(int bx, int by, int bz);
float d263_final_get(int bx, int by, int bz);

/* Staged climate gate (fast tier only): derive the shifted (x,z) position once
 * from the two offset lookups, then evaluate each climate field lazily on
 * demand.  Every expression and float rounding is identical to the original
 * climate263() used by d263_*_get(), so the returned values are bit-identical;
 * each field getter memoises its result in *c.  Callers must apply the same
 * thresholds/order as before (nothing is skipped by this API itself). */
typedef struct {
    double x, z;
    float ero, temp, ridge, cont, veg;
    unsigned char got; /* bit0 ero, bit1 temp, bit2 ridge, bit3 cont, bit4 veg */
} d263_climate_pos;
void d263_climate_begin(int bx, int bz, d263_climate_pos *c);
float d263_climate_erosion(d263_climate_pos *c);
/* Fast-tier erosion gate with the same accept/reject decision as the old
 * (ero in [0.50,1.30] && eroQ > 5499) test for Default, using a sound
 * partial-sum early exit.  For LargeBiomes the 1.30 upper bound is not
 * applied: large erosion only rejects eroQ <= 5499 (the lower bound stays).
 * Memoises c->ero only when the exact value was computed. */
int d263_climate_erosion_gate(d263_climate_pos *c);
float d263_climate_temperature(d263_climate_pos *c);
float d263_climate_ridge(d263_climate_pos *c);
float d263_climate_continent(d263_climate_pos *c);
float d263_climate_vegetation(d263_climate_pos *c);

/* 26.4 UpscaleFunction interpolation variant (x then z, (1-a)v0+a v1, y by
 * multiplication instead of accumulation).  Affects final_density chunk
 * evaluation only; 26.3 behaviour is the default. */
void d263_set_upscale_264(int enabled);

/* sampleVolume path: full chunk 16x384x16, index = y + (x + z*16)*384, y=0 -> blockY=-64 */
void d263_final_chunk(int chunk_x, int chunk_z, float *out /* 98304 */);
/* sampleVolume path: 1x384x1 column at (bx, bz), out[y] y=0 -> blockY=-64 */
void d263_final_col(int bx, int bz, float *out /* 384 */);
float d263_chunk_surface_level_vol(int chunk_x, int chunk_z, float *out /* 16*384*16, same index */);

float d263_entrances_get(int bx, int by, int bz);
float d263_noodle_get(int bx, int by, int bz);
float d263_pillars_get(int bx, int by, int bz);
float d263_spaghetti_2d_get(int bx, int by, int bz);
float d263_spaghetti_2d_thickness_modulator_get(int bx, int by, int bz);
float d263_spaghetti_roughness_function_get(int bx, int by, int bz);

#endif
