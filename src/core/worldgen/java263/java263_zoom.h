#ifndef JAVA263_ZOOM_H
#define JAVA263_ZOOM_H

#include <stdint.h>

/* BiomeManager.obfuscateSeed(seed) = Hashing.sha256().hashLong(seed).asLong().
 * Guava hashes the long little-endian and reads the first 8 digest bytes as a
 * little-endian long.  Verified for the reference seed: 62398863931286282. */
uint64_t java263_obfuscate_seed(uint64_t seed);

/* The 16x16 swamp mask exactly as MaterialSystem/MaterialRuleContext see it:
 * biomeManager.getBiome(blockX, 62, blockZ) == swamp.  This is the fuzzy
 * 8-corner BiomeManager zoom, NOT the raw quart biome at y=62.  gate263_init
 * (or the caller's density init) must be called with the world seed first.
 * Output index is x + z*16. */
void java263_zoom_swamp_mask(int chunk_x, int chunk_z, uint8_t out256[256]);

#endif
