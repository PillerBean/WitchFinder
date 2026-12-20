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

#endif
