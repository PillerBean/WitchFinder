#ifndef CARVER263_H
#define CARVER263_H
#include <stdint.h>

/* Apply 26.3 carvers to a chunk.
 * state: 16*16*384 block states, index=(z*16+x)*384+(y+64), values 0=air,1=solid,2=water,3=lava.
 * Requires aq263_begin_chunk(target) to be current. */
void crv263_apply(int target_chunk_x, int target_chunk_z, uint64_t world_seed, uint8_t *state);

/* 26.4 Mth.sin/cos changed table-index rounding: positive angles add +0.5
 * before the long cast (negative angles mirror via -sin / even cos).  C's
 * default matches 26.3 (no +0.5); enable this for the 26.4 tree profile. */
void crv263_set_mth_264(int enabled);

#endif
