#ifndef DENSITY263_H
#define DENSITY263_H

#include <stdint.h>

/* 26.3 density functions port (float32), seed fixed at init. */
void d263_init(uint64_t seed);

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
