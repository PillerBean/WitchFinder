#ifndef SPREAD263_H
#define SPREAD263_H
#include <stdint.h>
/* One-tick postProcessGeneration fluid spread for marked water sources (y 58..63). */
void spread263_apply(int cx, int cz, uint8_t *state, uint8_t *wsrc, const uint8_t *mark);
void spread263_apply_region(uint8_t *st9, uint8_t *ws9, const uint8_t *mk9);
#endif
