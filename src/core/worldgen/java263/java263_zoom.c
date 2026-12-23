#include "java263_zoom.h"
#include "gate263.h"

#include <stdint.h>
#include <string.h>

/* ------------------------------------------------------------------------- */
/* Tiny SHA-256 (only used for BiomeManager.obfuscateSeed).                    */
/* ------------------------------------------------------------------------- */

static const uint32_t SHA_K[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
};

static uint32_t sha_ror(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

static uint32_t read_be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static void sha256_8le(uint64_t v, uint8_t out[32])
{
    uint8_t block[64];
    uint32_t w[64];
    uint32_t h[8] = {0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
                     0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};
    uint32_t iv[8];
    int i;
    for (i = 0; i < 8; i++) iv[i] = h[i];
    memset(block, 0, sizeof(block));
    for (i = 0; i < 8; i++) { block[i] = (uint8_t)(v & 0xffu); v >>= 8; }
    block[8] = 0x80u;
    block[63] = 0x40u; /* bit length = 64 bits, big-endian */
    for (i = 0; i < 16; i++) w[i] = read_be32(block + i * 4);
    for (i = 16; i < 64; i++) {
        uint32_t s0 = sha_ror(w[i - 15], 7) ^ sha_ror(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = sha_ror(w[i - 2], 17) ^ sha_ror(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    for (i = 0; i < 64; i++) {
        uint32_t S1 = sha_ror(h[4], 6) ^ sha_ror(h[4], 11) ^ sha_ror(h[4], 25);
        uint32_t ch = (h[4] & h[5]) ^ (~h[4] & h[6]);
        uint32_t t1 = h[7] + S1 + ch + SHA_K[i] + w[i];
        uint32_t S0 = sha_ror(h[0], 2) ^ sha_ror(h[0], 13) ^ sha_ror(h[0], 22);
        uint32_t maj = (h[0] & h[1]) ^ (h[0] & h[2]) ^ (h[1] & h[2]);
        uint32_t t2 = S0 + maj;
        h[7] = h[6]; h[6] = h[5]; h[5] = h[4]; h[4] = h[3] + t1;
        h[3] = h[2]; h[2] = h[1]; h[1] = h[0]; h[0] = t1 + t2;
    }
    for (i = 0; i < 8; i++) h[i] += iv[i];
    for (i = 0; i < 8; i++) {
        out[i * 4 + 0] = (uint8_t)(h[i] >> 24);
        out[i * 4 + 1] = (uint8_t)(h[i] >> 16);
        out[i * 4 + 2] = (uint8_t)(h[i] >> 8);
        out[i * 4 + 3] = (uint8_t)(h[i]);
    }
}

uint64_t java263_obfuscate_seed(uint64_t seed)
{
    uint8_t d[32];
    uint64_t r = 0;
    int i;
    sha256_8le(seed, d);
    for (i = 7; i >= 0; i--) r = (r << 8) | d[i];
    return r;
}

/* ------------------------------------------------------------------------- */
/* BiomeManager.getBiome(x, y, z) fuzzy zoom.                                 */
/* ------------------------------------------------------------------------- */

#define ZOOM_MULT 6364136223846793005ULL
#define ZOOM_INC 1442695040888963407ULL

static int floor_div4(int v)
{
    return v >= 0 ? v / 4 : -(((-v) + 3) / 4);
}

/* 26.3 LinearCongruentialGenerator.next(seed, value) (stateless step). */
static uint64_t zoom_lcg(uint64_t seed, uint64_t value)
{
    uint64_t r = seed * (seed * ZOOM_MULT + ZOOM_INC);
    return r + value;
}

static double zoom_fiddle(uint64_t rval)
{
    double u = (double)((rval >> 24) & 1023ULL) / 1024.0;
    return (u - 0.5) * 0.9;
}

static double zoom_fiddled_distance(uint64_t zoom_seed, int cx, int cy, int cz,
                                    double dx, double dy, double dz)
{
    uint64_t r;
    double fx, fy, fz, ax, ay, az;
    r = zoom_lcg(zoom_seed, (uint64_t)(int64_t)cx);
    r = zoom_lcg(r, (uint64_t)(int64_t)cy);
    r = zoom_lcg(r, (uint64_t)(int64_t)cz);
    r = zoom_lcg(r, (uint64_t)(int64_t)cx);
    r = zoom_lcg(r, (uint64_t)(int64_t)cy);
    r = zoom_lcg(r, (uint64_t)(int64_t)cz);
    fx = zoom_fiddle(r);
    r = zoom_lcg(r, zoom_seed);
    fy = zoom_fiddle(r);
    r = zoom_lcg(r, zoom_seed);
    fz = zoom_fiddle(r);
    ax = dx + fx; ay = dy + fy; az = dz + fz;
    return az * az + ay * ay + ax * ax;
}

void java263_zoom_swamp_mask(int chunk_x, int chunk_z, uint8_t out256[256])
{
    /* For block y=62: ay=60 -> parent quart y=15; corners use qy 15 and 16.
     * Block x in [16cx,16cx+15] -> ax=x-2 in [16cx-2,16cx+13] -> parent
     * quart px in [4cx-1, 4cx+3]; the fuzzy-zoom corners are px and px+1, so
     * the quart corner table spans [4cx-1, 4cx+4] -- SIX columns/rows, not 5.
     * Same for z. */
    const int qx0 = 4 * chunk_x - 1;
    const int qz0 = 4 * chunk_z - 1;
    int qb[6][6][2];
    uint64_t zoom_seed;
    int ix, iz, qy, lx, lz, i;

    for (iz = 0; iz < 6; iz++)
        for (ix = 0; ix < 6; ix++)
            for (qy = 0; qy < 2; qy++)
                qb[ix][iz][qy] = gate263_biome_at(qx0 + ix, 15 + qy, qz0 + iz);

    zoom_seed = java263_obfuscate_seed(gate263_world_seed());

    for (lz = 0; lz < 16; lz++) {
        for (lx = 0; lx < 16; lx++) {
            const int x = chunk_x * 16 + lx;
            const int z = chunk_z * 16 + lz;
            const int ax = x - 2, az = z - 2;
            const int px = floor_div4(ax), pz = floor_div4(az);
            const double fx = (double)(ax - px * 4) / 4.0;
            const double fz = (double)(az - pz * 4) / 4.0;
            /* y=62 -> ay=60, py=15, fy=0.0 exactly. */
            const int py = 15;
            const double fy = 0.0;
            double best = 1e300;
            int bi = 0;
            int bx, by, bz, id;
            for (i = 0; i < 8; i++) {
                int x_even = (i & 4) == 0;
                int y_even = (i & 2) == 0;
                int z_even = (i & 1) == 0;
                int cx = px + (x_even ? 0 : 1);
                int cy = py + (y_even ? 0 : 1);
                int cz = pz + (z_even ? 0 : 1);
                double dx = x_even ? fx : fx - 1.0;
                double dy = y_even ? fy : fy - 1.0;
                double dz = z_even ? fz : fz - 1.0;
                double d = zoom_fiddled_distance(zoom_seed, cx, cy, cz, dx, dy, dz);
                if (d < best) { best = d; bi = i; }
            }
            bx = px + ((bi & 4) ? 1 : 0);
            by = py + ((bi & 2) ? 1 : 0);
            bz = pz + ((bi & 1) ? 1 : 0);
            id = qb[bx - qx0][bz - qz0][by - 15];
            out256[lx + lz * 16] = (uint8_t)(id == 6 ? 1 : 0);
        }
    }
}
