#ifndef HEIGHT263_H
#define HEIGHT263_H

#include <stdint.h>

/* Exact Java 26.3 terrain-generation heightmap evaluator.
 *
 * Pipeline (all bit-exact against 26.3, verified on a 225-chunk tick-frozen
 * oracle batch, carver-on and carver-off):
 *   final_density 16x384x16 float32 volume
 *   -> Aquifer chunk-volume doFill
 *   -> MaterialRule swamp surface (BiomeManager fuzzy-zoomed y=62 swamp mask)
 *   -> carvers (cave / cave_extra / canyon, uncarvable, hasGrass topMaterial)
 *   -> LevelChunk.postProcessGeneration one-tick marked-water spread over a
 *      3x3 chunk region (cross-chunk flow)
 *   -> first non-air y per column (MOTION_BLOCKING_NO_LEAVES terrain-only form)
 *
 * The evaluator is the exact generation-time heightmap; it does NOT include
 * features, structures/Beardifier or later fluid ticks.  A caller evaluating
 * a single chunk pays for the 3x3 region because cross-chunk spread needs the
 * neighbours (the center result is exact; results for neighbours are not
 * retained).  Mutable C-port state is thread-local (wf_tls.h), so independent
 * contexts may be evaluated concurrently on different threads; a single
 * context / thread must use one seed at a time (do not interleave contexts of
 * different seeds on the same thread).
 */

typedef struct java263_ctx java263_ctx;

java263_ctx *java263_ctx_create(uint64_t seed);
void java263_ctx_destroy(java263_ctx *ctx);

/* Evaluate the center chunk. out256[x + z*16] is the generation-time height
 * (first non-air block y + 1; -64 for an all-air column).  use_carver=1 is the
 * real generator; use_carver=0 exists for oracle carver A/B tests. */
void java263_eval_chunk(java263_ctx *ctx, int chunk_x, int chunk_z,
                        int use_carver, int out256[256]);

/* Same generation-time heights, but only evaluates the four chunks that can
 * influence a swamp-hut footprint (centre + N + W + NW); columns outside
 * local x/z 0..8 must not be used.  Exact for footprint columns; ~2x faster
 * than the full 3x3 evaluation used by the predictor/search. */
void java263_eval_chunk_footprint(java263_ctx *ctx, int chunk_x, int chunk_z,
                                  int use_carver, int out256[256]);

/* Integer (Java truncating) mean of generation-time heights over the given
 * inclusive block rectangle, used for HPos. */
int java263_mean_height(const int heights[256], int x0, int z0, int x1, int z1);

#endif
