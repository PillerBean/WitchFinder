#ifndef AQUIFER263_H
#define AQUIFER263_H

#include <stdint.h>

/* return values of aq263_compute_substance */
#define AQ_SOLID (-1)
#define AQ_AIR 0
#define AQ_WATER 1
#define AQ_LAVA 2

void aq263_init(uint64_t seed);

/* volume = chunk 16x384x16 at chunk (cx,cz). */
void aq263_begin_chunk(int chunk_x, int chunk_z);
/* volume = 1x384x1 column at block (bx,bz). */
void aq263_begin_column(int bx, int bz);

int aq263_compute_substance(int bx, int by, int bz, double density);
int aq263_skip_sampling_above_y(void);
int aq263_last_should_schedule(void);

/* exposed for tests: surface-level cache used by computeFluid (see 26.3 ctor). */
int aq263_surface_level(int bx, int bz);

#endif
