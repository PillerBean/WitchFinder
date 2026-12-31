/* 26.3 end-to-end swamp-hut biome gate: density getters -> quantize -> exact RTree.
 * Lookup layer only; sampling uses the port/src float32 sampleValue getters. */
#include "gate263.h"
#include "wf_tls.h"
#include "biome_lookup_263.h"
#include "biome_lookup_262.h"
#include "biome_lookup_264.h"
#include "biome_lookup_215.h"
#include "biome_lookup_21wd.h"
#include "biome_lookup_20.h"
#include "biome_lookup_18.h"
#include "biome_lookup_192.h"
#include "biome_lookup_194.h"
#include "biome_lookup_120.h"
#include "density263.h"
#include "aquifer263.h"

static WF_J263_TLS uint64_t g_gate263_seed;
static WF_J263_TLS int g_gate263_tree_version = GATE263_TREE_263;
static WF_J263_TLS int g_gate263_world_type = 0;
static WF_J263_TLS int (*g_gate263_lookup)(const int64_t np[6]) = biome263_lookup;

void gate263_set_tree_version(int version)
{
    if (version == GATE263_TREE_262) {
        g_gate263_tree_version = GATE263_TREE_262;
        g_gate263_lookup = biome262_lookup;
    } else if (version == GATE263_TREE_264) {
        g_gate263_tree_version = GATE263_TREE_264;
        g_gate263_lookup = biome264_lookup;
    } else if (version == GATE263_TREE_215) {
        g_gate263_tree_version = GATE263_TREE_215;
        g_gate263_lookup = biome215_lookup;
    } else if (version == GATE263_TREE_21WD) {
        g_gate263_tree_version = GATE263_TREE_21WD;
        g_gate263_lookup = biome21wd_lookup;
    } else if (version == GATE263_TREE_20) {
        g_gate263_tree_version = GATE263_TREE_20;
        g_gate263_lookup = biome20_lookup;
    } else if (version == GATE263_TREE_18) {
        g_gate263_tree_version = GATE263_TREE_18;
        g_gate263_lookup = biome18_lookup;
    } else if (version == GATE263_TREE_192) {
        g_gate263_tree_version = GATE263_TREE_192;
        g_gate263_lookup = biome192_lookup;
    } else if (version == GATE263_TREE_194) {
        g_gate263_tree_version = GATE263_TREE_194;
        g_gate263_lookup = biome194_lookup;
    } else if (version == GATE263_TREE_120) {
        g_gate263_tree_version = GATE263_TREE_120;
        g_gate263_lookup = biome120_lookup;
    } else {
        g_gate263_tree_version = GATE263_TREE_263;
        g_gate263_lookup = biome263_lookup;
    }
}

int gate263_tree_version(void)
{
    return g_gate263_tree_version;
}

void gate263_set_world_type(int world_type)
{
    if (world_type < 0 || world_type > 3) world_type = 0;
    g_gate263_world_type = world_type;
    /* LargeBiomes uses the *_large climate names; SingleSwamp and Default
     * keep the default climate (single's gate is bypassed; terrain stays on
     * the default climate).  Amplified keeps the default climate/biome/RTree
     * gate, but its terrain splines and slide parameters are amplified (d263
     * code 3).  Mapping: 1 -> 1, 3 -> 3, 0/2 -> 0. */
    d263_set_world_type(world_type == 1 ? 1 : (world_type == 3 ? 3 : 0));
}

int gate263_world_type(void)
{
    return g_gate263_world_type;
}

uint64_t gate263_world_seed(void)
{
    return g_gate263_seed;
}

/* QuartPos.fromBlock(v) = v >> 2 with floor semantics. */
static int qfloor4(int v)
{
    return v >= 0 ? v / 4 : -(((-v) + 3) / 4);
}

void gate263_init(uint64_t seed)
{
    g_gate263_seed = seed;
    d263_set_upscale_264(g_gate263_tree_version == GATE263_TREE_264);
    d263_set_world_type(g_gate263_world_type == 1 ? 1
                        : (g_gate263_world_type == 3 ? 3 : 0));
    d263_init(seed);
    aq263_init(seed);
}

void gate263_climate(int qx, int qy, int qz, int64_t np[6])
{
    const int bx = qx * 4;
    const int by = qy * 4;
    const int bz = qz * 4;
    const float t = d263_temperature_get(bx, by, bz);
    const float h = d263_vegetation_get(bx, by, bz);
    const float c = d263_continents_get(bx, by, bz);
    const float e = d263_erosion_get(bx, by, bz);
    const float d = d263_depth_get(bx, by, bz);
    const float w = d263_ridges_get(bx, by, bz);

    /* Climate.quantizeCoord(f) = (long)(f * 10000.0F) -- float multiply, then trunc. */
    np[0] = (int64_t)(t * 10000.0f);
    np[1] = (int64_t)(h * 10000.0f);
    np[2] = (int64_t)(c * 10000.0f);
    np[3] = (int64_t)(e * 10000.0f);
    np[4] = (int64_t)(d * 10000.0f);
    np[5] = (int64_t)(w * 10000.0f);
}

int gate263_bool_is_swamp(const int64_t np[6])
{
    if (g_gate263_world_type == 2) return 1;
    return g_gate263_lookup(np) == BIOME263_BIOME_SWAMP;
}

int gate263_biome_at(int qx, int qy, int qz)
{
    if (g_gate263_world_type == 2) return BIOME263_BIOME_SWAMP;
    int64_t np[6];
    gate263_climate(qx, qy, qz, np);
    return g_gate263_lookup(np);
}

/* Structure.couldValidBiomeExistInTerrainColumn:
 *   quartX/Z = center block >> 2; quartY from QuartPos.fromBlock(minY-1) to
 *   QuartPos.fromBlock(maxY), inclusive: -64-1=-65 => -17, 320 => 80.
 * The five non-depth climate values are y-independent (y_scale=0 in the
 * shifted noise), depth uses by; we still call the public getters for each qy
 * so this is literally the same Climate.Sampler.sample path. */
int gate263_precheck(int qx, int qz)
{
    if (g_gate263_world_type == 2) return 1;
    int qy;
    for (qy = -17; qy <= 80; qy++) {
        int64_t np[6];
        gate263_climate(qx, qy, qz, np);
        if (g_gate263_lookup(np) == BIOME263_BIOME_SWAMP) return 1;
    }
    return 0;
}

int gate263_gate(int start_y, int qx, int qz)
{
    if (g_gate263_world_type == 2) return 1;
    int64_t np[6];
    int qy = qfloor4(start_y);
    gate263_climate(qx, qy, qz, np);
    return gate263_bool_is_swamp(np);
}

int gate263_gate_at_block(int start_y, int block_x, int block_z)
{
    return gate263_gate(start_y, qfloor4(block_x), qfloor4(block_z));
}

int gate263_precheck_at_block(int block_x, int block_z)
{
    return gate263_precheck(qfloor4(block_x), qfloor4(block_z));
}

int gate263_baseheight(int block_x, int block_z)
{
    float fd[384];
    int yi;

    d263_final_col(block_x, block_z, fd);
    aq263_begin_column(block_x, block_z);

    for (yi = 383; yi >= 0; yi--) {
        int substance = aq263_compute_substance(block_x, yi - 64, block_z, (double)fd[yi]);
        if (substance != AQ_AIR) return yi - 64 + 1;
    }
    return -64;
}

int gate263_start_y(int block_x, int block_z)
{
    return gate263_baseheight(block_x, block_z) - 1;
}

const char *gate263_biome_name(int biome_id)
{
    return biome263_biome_name(biome_id);
}

int gate263_biome_is_swamp(int biome_id)
{
    return biome_id == BIOME263_BIOME_SWAMP;
}
