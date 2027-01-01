#include "height263.h"
#include "wf_tls.h"
#include "density263.h"
#include "aquifer263.h"
#include "carver263.h"
#include "surface263.h"
#include "spread263.h"
#include "gate263.h"
#include "java263_zoom.h"
#include "../java_legacy/legacy_density.h"

#include <stdlib.h>
#include <string.h>
#include <math.h>

#define JAVA263_CHUNK_VOL 98304

struct java263_ctx {
    uint64_t seed;
    uint8_t st[9][JAVA263_CHUNK_VOL];
    uint8_t mk[9][JAVA263_CHUNK_VOL];
    uint8_t ws[9][JAVA263_CHUNK_VOL];
    uint8_t bio[9][256];
    float fd[JAVA263_CHUNK_VOL];
    uint8_t pre62[256];
    legacy_density_ctx *legacy;
    int legacy_tree, legacy_wt;
};

extern WF_J263_TLS uint8_t *crv263_mark_out;
extern WF_J263_TLS const uint8_t *crv263_biome_swamp;
static WF_J263_TLS int g_java263_spread_enabled = 1;
static WF_J263_TLS int g_java263_mark_surface_water = 1;
/* Legacy (pre-26.3) float32 boundary fallback threshold.  d263 and the
 * archived legacy double stack differ by <~1e-6 in final_density; cells whose
 * |density| is below this are re-evaluated with the old double stack so the
 * top-block sign matches the original 1.19–26.2 code. */
static WF_J263_TLS double g_legacy_density_eps = 1e-4;
static WF_J263_TLS long g_legacy_density_calls = 0;

void java263_set_legacy_density_eps(double eps) { g_legacy_density_eps = eps; }
double java263_legacy_density_eps(void) { return g_legacy_density_eps; }
long java263_legacy_density_calls(void) { return g_legacy_density_calls; }

void java263_set_spread_enabled(int enabled)
{
    g_java263_spread_enabled = enabled ? 1 : 0;
}

int java263_spread_enabled(void)
{
    return g_java263_spread_enabled;
}

void java263_set_mark_surface_water(int enabled)
{
    g_java263_mark_surface_water = enabled ? 1 : 0;
}

java263_ctx *java263_ctx_create(uint64_t seed)
{
    java263_ctx *ctx = (java263_ctx *)calloc(1, sizeof(*ctx));
    if (!ctx) return NULL;
    ctx->seed = seed;
    ctx->legacy_tree = -1;
    ctx->legacy_wt = -1;
    gate263_init(seed);
    return ctx;
}

void java263_ctx_destroy(java263_ctx *ctx)
{
    if (!ctx) return;
    if (ctx->legacy) legacy_density_destroy(ctx->legacy);
    free(ctx);
}

/* Legacy era = every Java group except 26.3 (tree 0) and 26.4 (tree 2). */
static int is_legacy_tree(int tree)
{
    return tree != GATE263_TREE_263 && tree != GATE263_TREE_264;
}

static legacy_density_ctx *legacy_for(java263_ctx *ctx)
{
    int tree = gate263_tree_version();
    int wt = d263_world_type();
    if (!is_legacy_tree(tree)) return NULL;
    if (ctx->legacy && ctx->legacy_tree == tree && ctx->legacy_wt == wt)
        return ctx->legacy;
    if (ctx->legacy) legacy_density_destroy(ctx->legacy);
    ctx->legacy = legacy_density_create(ctx->seed, wt);
    ctx->legacy_tree = tree;
    ctx->legacy_wt = wt;
    return ctx->legacy;
}

/* doFill -> MaterialRule surface -> carver/topMaterial; outputs the state and
 * postProcessGeneration marks for one chunk before the fluid-spread tick. */
static void build_chunk_pre(java263_ctx *ctx, int cx, int cz, int use_carver,
                            const uint8_t *swamp, uint8_t *state, uint8_t *mark)
{
    uint64_t seed = ctx->seed;
    int x, y, z;
    d263_init(seed);
    aq263_init(seed);
    d263_final_chunk(cx, cz, ctx->fd);
    aq263_begin_chunk(cx, cz);
    memset(mark, 0, JAVA263_CHUNK_VOL);
    legacy_density_ctx *lctx = legacy_for(ctx);
    for (z = 0; z < 16; z++) {
        for (x = 0; x < 16; x++) {
            int bx = cx * 16 + x, bz = cz * 16 + z;
            for (y = 0; y < 384; y++) {
                int idx = (z * 16 + x) * 384 + y;
                double dens = (double)ctx->fd[idx];
                if (lctx && fabs(dens) <= g_legacy_density_eps) {
                    dens = legacy_density_at(lctx, bx, -64 + y, bz);
                    g_legacy_density_calls++;
                }
                int s = aq263_compute_substance(bx, -64 + y, bz, dens);
                state[idx] = (uint8_t)((s == AQ_SOLID) ? 1 : (s == AQ_AIR ? 0 : (s == AQ_WATER ? 2 : 3)));
                mark[idx] = (uint8_t)((s == AQ_WATER && aq263_last_should_schedule()) ? 1 : 0);
            }
        }
    }
    for (z = 0; z < 16; z++)
        for (x = 0; x < 16; x++)
            ctx->pre62[x + z * 16] = state[(z * 16 + x) * 384 + 62 + 64];

    surface263_material_swamp(cx, cz, state, swamp);
    if (g_java263_mark_surface_water) {
        for (z = 0; z < 16; z++)
            for (x = 0; x < 16; x++) {
                int idx = (z * 16 + x) * 384 + 62 + 64;
                if (ctx->pre62[x + z * 16] != 2 && state[idx] == 2) mark[idx] = 1;
            }
    }

    crv263_mark_out = mark;
    crv263_biome_swamp = swamp;
    if (use_carver) crv263_apply(cx, cz, seed, state);
    crv263_mark_out = NULL;
    crv263_biome_swamp = NULL;
}

static void eval_chunk_impl(java263_ctx *ctx, int cx, int cz, int use_carver,
                            int out256[256], int footprint_only)
{
    int k, x, z;
    crv263_set_mth_264(gate263_tree_version() == GATE263_TREE_264);
    for (k = 0; k < 9; k++) {
        if (footprint_only && k != 0 && k != 1 && k != 3 && k != 4) {
            /* Footprint columns (local x/z 0..8) can only be reached in one
             * fluid tick from the centre, N, W or NW chunk.  E/S/SW/SE
             * neighbours are processed after the centre and only touch local
             * x=15 / z=15, which no swamp-hut footprint includes.  Leave them
             * empty so the 3x3 spread loop skips them. */
            memset(ctx->st[k], 0, JAVA263_CHUNK_VOL);
            memset(ctx->ws[k], 0, JAVA263_CHUNK_VOL);
            memset(ctx->mk[k], 0, JAVA263_CHUNK_VOL);
            continue;
        }
        int ncx = cx - 1 + (k % 3);
        int ncz = cz - 1 + (k / 3);
        java263_zoom_swamp_mask(ncx, ncz, ctx->bio[k]);
        build_chunk_pre(ctx, ncx, ncz, use_carver, ctx->bio[k], ctx->st[k], ctx->mk[k]);
        for (x = 0; x < JAVA263_CHUNK_VOL; x++)
            ctx->ws[k][x] = (uint8_t)(ctx->st[k][x] == 2 ? 1 : 0);
    }
    if (g_java263_spread_enabled) {
        spread263_apply_region(&ctx->st[0][0], &ctx->ws[0][0], &ctx->mk[0][0]);
    }
    for (z = 0; z < 16; z++) {
        for (x = 0; x < 16; x++) {
            int y, h = -64;
            for (y = 383; y >= 0; y--) {
                if (ctx->st[4][(z * 16 + x) * 384 + y] != 0) { h = (-64 + y) + 1; break; }
            }
            out256[x + z * 16] = h;
        }
    }
}

void java263_eval_chunk(java263_ctx *ctx, int cx, int cz, int use_carver,
                        int out256[256])
{
    eval_chunk_impl(ctx, cx, cz, use_carver, out256, 0);
}

void java263_eval_chunk_footprint(java263_ctx *ctx, int cx, int cz, int use_carver,
                                  int out256[256])
{
    eval_chunk_impl(ctx, cx, cz, use_carver, out256, 1);
}

int java263_debug_state_column(java263_ctx *ctx, int cx, int cz, int lx, int lz,
                               uint8_t out384[384])
{
    int h[256];
    eval_chunk_impl(ctx, cx, cz, 1, h, 0);
    memcpy(out384, &ctx->st[4][((size_t)lz * 16 + lx) * 384], 384);
    return h[lx + lz * 16];
}

static int floor_mod16(int v)
{
    int r = v % 16;
    return r < 0 ? r + 16 : r;
}

int java263_mean_height(const int heights[256], int x0, int z0, int x1, int z1)
{
    int x, z, sum = 0, n = 0;
    for (z = z0; z <= z1; z++)
        for (x = x0; x <= x1; x++) {
            sum += heights[floor_mod16(x) + floor_mod16(z) * 16];
            n++;
        }
    return n ? sum / n : 0;
}
