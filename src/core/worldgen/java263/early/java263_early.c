/* Native early-structure piece geometry (26.3).
 *
 * mineshaft263.c is the 26.3 cubiomes mineshaft generator copy from the
 * early263 research line, extended with the trailing RNG so the caller can
 * replay StructurePiecesBuilder.moveBelowSeaLevel(63, -64, random, 10).
 * This file wraps it into a small tracked API for the Java 26.3 predictor.
 * The source includes cubiomes reference headers (reference/cubiomes); only
 * this translation unit depends on them.
 */
#include "java263_early.h"

#include <stdlib.h>
#include <string.h>

#include "finders.h"
#include "features/piece.h"
#include "features/mineshaft.h"

extern int getMineshaftPieces263(Piece *list, int n, int mc, uint64_t seed,
                                 int chunkX, int chunkZ, uint64_t *outRng);

/* Link-only stubs for cubiomes loot helpers not called by the piece generator
 * (same technique as early263/src/harness.c). */
int __builtin_popcountll(unsigned long long x)
{
    int c = 0;
    while (x) { c += (int)(x & 1ULL); x >>= 1; }
    return c;
}
const uint64_t xrms[64][128][2] = {{{{0}}}};
uint64_t getPopulationSeed(int mc, uint64_t ws, int x, int z)
{
    (void)mc; (void)ws; (void)x; (void)z;
    return 0;
}

static int mc_for_version_id(int version_id)
{
    switch (version_id) {
        case 0: return MC_26_3;
        case 1: return MC_26_2;
        case 2: return MC_26_1;
        case 3: return MC_1_21_5;
        case 4: return MC_1_21_4;
        case 5: return MC_1_21_3;
        case 6: return MC_26_4;
        case 7: return MC_1_20_6;
        case 8: return MC_1_19_4;
        case 9: return MC_1_19_2;
        case 10: return MC_1_18_2;
        default: return -1;
    }
}

int java263_mineshaft_pieces_mc(uint64_t seed, int chunk_x, int chunk_z, int mc,
                                Java263PieceBox *out, int capacity)
{
    const int kCapacity = 4096;
    Piece *list;
    uint64_t rng = 0;
    int n, i, min_y, max_y, max_allowed_y, y1_pos, dy, count;
    if (!out || capacity <= 0) return 0;
    list = (Piece *)calloc((size_t)kCapacity, sizeof(Piece));
    if (!list) return 0;
    n = getMineshaftPieces263(list, kCapacity, mc, seed, chunk_x, chunk_z, &rng);
    if (n <= 0) { free(list); return 0; }

    min_y = list[0].bb0.y;
    max_y = list[0].bb1.y;
    for (i = 1; i < n; i++) {
        if (list[i].bb0.y < min_y) min_y = list[i].bb0.y;
        if (list[i].bb1.y > max_y) max_y = list[i].bb1.y;
    }
    /* StructurePiecesBuilder.moveBelowSeaLevel(seaLevel=63, minY=-64, random, offset=10) */
    max_allowed_y = 63 - 10;
    y1_pos = (max_y - min_y + 1) + (-64) + 1;
    if (y1_pos < max_allowed_y) y1_pos += nextInt(&rng, max_allowed_y - y1_pos);
    dy = y1_pos - max_y;

    count = n < capacity ? n : capacity;
    for (i = 0; i < count; i++) {
        out[i].x0 = list[i].bb0.x; out[i].y0 = list[i].bb0.y + dy; out[i].z0 = list[i].bb0.z;
        out[i].x1 = list[i].bb1.x; out[i].y1 = list[i].bb1.y + dy; out[i].z1 = list[i].bb1.z;
    }
    free(list);
    return count;
}

int java263_mineshaft_pieces(uint64_t seed, int chunk_x, int chunk_z,
                             Java263PieceBox *out, int capacity)
{
    return java263_mineshaft_pieces_mc(seed, chunk_x, chunk_z, MC_26_3, out, capacity);
}

int java263_mineshaft_pieces_version(uint64_t seed, int chunk_x, int chunk_z,
                                     int version_id, Java263PieceBox *out, int capacity)
{
    const int mc = mc_for_version_id(version_id);
    if (mc < 0) return 0;
    return java263_mineshaft_pieces_mc(seed, chunk_x, chunk_z, mc, out, capacity);
}
