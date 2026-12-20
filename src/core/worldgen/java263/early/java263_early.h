#ifndef JAVA263_EARLY_H
#define JAVA263_EARLY_H

#include <stdint.h>

/* Exact 26.3 normal-mineshaft piece boxes (after StructurePiecesBuilder
 * moveBelowSeaLevel(63, -64, random, 10)).  Returns piece count, 0 on failure.
 * Based on the 26.3 cubiomes mineshaft generator (same algorithm as 26.3:
 * nextDouble + room at (chunkX*16+2, 50, chunkZ*16+2)); the final Y replay is
 * required for 26.3 (cubiomes itself returns the unadjusted Y=50 boxes). */
typedef struct Java263PieceBox {
    int x0, y0, z0;
    int x1, y1, z1;
} Java263PieceBox;

int java263_mineshaft_pieces(uint64_t seed, int chunk_x, int chunk_z,
                             Java263PieceBox *out, int capacity);

/* Same with an explicit cubiomes MC_* version (used by version-aware early
 * risk; all 1.21+ versions take the mc > MC_1_18_2 branch in cubiomes, and
 * 26.2's MineshaftPieces is logically identical to 26.3's after normalising
 * the StructurePieceAccessor -> StructurePiecesBuilder refactor). */
int java263_mineshaft_pieces_mc(uint64_t seed, int chunk_x, int chunk_z, int mc,
                                Java263PieceBox *out, int capacity);

/* versionId: product Java registry id 0=26.3,1=26.2,2=1.21.6-26.1.2,3=1.21.5,
 * 4=1.21.4,5=1.21-1.21.3,6=26.4. */
int java263_mineshaft_pieces_version(uint64_t seed, int chunk_x, int chunk_z,
                                     int version_id, Java263PieceBox *out, int capacity);

#endif
