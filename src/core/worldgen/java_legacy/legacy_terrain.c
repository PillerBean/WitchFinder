/* lysh terrain.c —— 见 terrain.h 顶部的语义与陷阱说明。 */
#include "terrain.h"

void lgl_terrain_init(lgl_terrain *t, uint64_t world_seed, int large_biomes) {
    lgl_dblnoise_from_seed_id(&t->shift, world_seed, "minecraft:offset");
    lgl_dblnoise_from_seed_id(&t->continentalness, world_seed,
                               large_biomes ? "minecraft:continentalness_large"
                                            : "minecraft:continentalness");
    lgl_dblnoise_from_seed_id(&t->erosion, world_seed,
                               large_biomes ? "minecraft:erosion_large" : "minecraft:erosion");
    lgl_dblnoise_from_seed_id(&t->weirdness, world_seed, "minecraft:ridge");
    t->semantics_261 = 0;       /* 默认 1.18.2 语义（全程 float） */
    t->amplified = 0;
}

void lgl_terrain_set_semantics_261(lgl_terrain *t, int on) { t->semantics_261 = on ? 1 : 0; }
void lgl_terrain_set_amplified(lgl_terrain *t, int on) { t->amplified = on ? 1 : 0; }

/* NoiseColumnSampler.sampleShiftNoise(int a, int b, int c) = shift.sample(a,b,c) * 4.0 */
static inline double sample_shift(const lgl_terrain *t, int a, int b, int c) {
    return lgl_dblnoise_sample(&t->shift, (double)a, (double)b, (double)c) * 4.0;
}

void lgl_terrain_info_at(const lgl_terrain *t, int biome_x, int biome_z, lgl_terrain_info *out) {
    /* ⚠️ 第二个的实参顺序是 (biomeZ, biomeX, 0)，不是 (biomeZ, 0, biomeX) */
    double shifted_x = (double)biome_x + sample_shift(t, biome_x, 0, biome_z);
    double shifted_z = (double)biome_z + sample_shift(t, biome_z, biome_x, 0);

    /* 气候噪声不加缩放；y 恒为 0 → 走 y=0 特化 */
    double c = lgl_dblnoise_sample_y0(&t->continentalness, shifted_x, shifted_z);
    double w = lgl_dblnoise_sample_y0(&t->weirdness, shifted_x, shifted_z);
    double e = lgl_dblnoise_sample_y0(&t->erosion, shifted_x, shifted_z);

    out->shifted_x = shifted_x;
    out->shifted_z = shifted_z;
    out->continentalness = c;
    out->weirdness = w;
    out->erosion = e;

    /* ⚠️ 顺序是 (continentalness, erosion, weirdness)，不是 (cont, weird, ero) */
    if (t->amplified) {
        out->point = lgl_terrain_noise_point_amp_261(c, e, w);
    } else if (t->semantics_261) {
        out->point = lgl_terrain_noise_point_261(c, e, w);
    } else {
        out->point = lgl_terrain_noise_point((float)c, (float)e, (float)w);
    }
}
