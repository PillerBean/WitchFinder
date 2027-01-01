/* Legacy double final_density bridge — see legacy_density.h.
 *
 * The interpolation/grid logic mirrors the archived phase2.c:
 *   cell = block >> 2, cell_y = (blockY + 64) / 8, 4x8x4 trilinear lerp
 *   of the double `interpolated` main value, then squeeze, then the three
 *   interpolated noodle children combined pointwise.
 */
#include "legacy_density.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "density.h"
#include "interp_noise.h"
#include "mcmath.h"
#include "terrain.h"

#define LEG_MIN_Y (-64)
#define LEG_HEIGHT 384
#define LEG_VBS 8
#define LEG_COUNT 48

struct legacy_density_ctx {
    lgl_terrain terrain;
    lgl_density density;
    lgl_interp_noise interp;
    int cell_x, cell_z;
    int valid;
    double main[4][LEG_COUNT + 1];
    double noodle[3][4][LEG_COUNT + 1];
};

static inline double lerp_d(double delta, double start, double end) {
    return start + delta * (end - start);
}

static inline double lerp3_d(double dx, double dy, double dz,
                             double n000, double n100, double n010, double n110,
                             double n001, double n101, double n011, double n111) {
    double xz00 = lerp_d(dy, n000, n010);
    double xz10 = lerp_d(dy, n100, n110);
    double xz01 = lerp_d(dy, n001, n011);
    double xz11 = lerp_d(dy, n101, n111);
    double z0 = lerp_d(dx, xz00, xz10);
    double z1 = lerp_d(dx, xz01, xz11);
    return lerp_d(dz, z0, z1);
}

static void sample_column(legacy_density_ctx *c, int cx, int cz, int slot,
                          double main_out[LEG_COUNT + 1]) {
    int bx = cx * 4, bz = cz * 4;
    lgl_terrain_info ti;
    lgl_terrain_info_at(&c->terrain, cx, cz, &ti);
    for (int i = 0; i <= LEG_COUNT; i++) {
        int y = LEG_MIN_Y + i * LEG_VBS;
        double base = lgl_interp_calculate_noise_261(&c->interp, bx, y, bz);
        main_out[i] = lgl_sample_noise_column(&c->density, bx, y, bz, &ti.point,
                                               base, 1, 0);
    }
    static const int CH[3] = {LYSH_NOODLE_THICKNESS, LYSH_NOODLE_RIDGE_A,
                              LYSH_NOODLE_RIDGE_B};
    for (int w = 0; w < 3; w++) {
        for (int i = 0; i <= LEG_COUNT; i++) {
            int y = LEG_MIN_Y + i * LEG_VBS;
            c->noodle[w][slot][i] = lgl_noodle_child(&c->density, CH[w], bx, y, bz);
        }
    }
}

static void ensure_cell(legacy_density_ctx *c, int cell_x, int cell_z) {
    if (c->valid && c->cell_x == cell_x && c->cell_z == cell_z) return;
    /* slots: 0=(x,z),1=(x+1,z),2=(x,z+1),3=(x+1,z+1) */
    sample_column(c, cell_x, cell_z, 0, c->main[0]);
    sample_column(c, cell_x + 1, cell_z, 1, c->main[1]);
    sample_column(c, cell_x, cell_z + 1, 2, c->main[2]);
    sample_column(c, cell_x + 1, cell_z + 1, 3, c->main[3]);
    c->cell_x = cell_x;
    c->cell_z = cell_z;
    c->valid = 1;
}

static double interp4(const double g[4][LEG_COUNT + 1], int rel_x, int rel_y,
                      int rel_z, int cell_y) {
    double dx = (double)rel_x / 4.0;
    double dy = (double)rel_y / 8.0;
    double dz = (double)rel_z / 4.0;
    return lerp3_d(dx, dy, dz,
                   g[0][cell_y], g[1][cell_y],
                   g[0][cell_y + 1], g[1][cell_y + 1],
                   g[2][cell_y], g[3][cell_y],
                   g[2][cell_y + 1], g[3][cell_y + 1]);
}

static double density_raw(legacy_density_ctx *c, int x, int y, int z) {
    lgl_terrain_info ti;
    lgl_terrain_info_at(&c->terrain, x >> 2, z >> 2, &ti);
    double base = lgl_interp_calculate_noise_261(&c->interp, x, y, z);
    return lgl_sample_noise_column(&c->density, x, y, z, &ti.point, base, 1, 0);
}

legacy_density_ctx *legacy_density_create(uint64_t seed, int world_type) {
    legacy_density_ctx *c = (legacy_density_ctx *)calloc(1, sizeof(*c));
    if (!c) return NULL;
    int large = world_type == 1;
    int amp = world_type == 3;
    lgl_terrain_init(&c->terrain, seed, large);
    lgl_terrain_set_semantics_261(&c->terrain, 1);
    if (amp) lgl_terrain_set_amplified(&c->terrain, 1);
    lgl_density_init(&c->density, seed);
    if (amp) lgl_density_set_amplified(&c->density, 1);
    lgl_interp_noise_init_261(&c->interp, seed, 0.25, 0.125, 80.0, 160.0, 8.0, 4, 8);
    return c;
}

void legacy_density_destroy(legacy_density_ctx *c) { free(c); }

double legacy_density_at(legacy_density_ctx *c, int bx, int by, int bz) {
    int y_off = by - LEG_MIN_Y;
    if (y_off < 0 || y_off >= LEG_HEIGHT) return density_raw(c, bx, by, bz);
    int cell_x = bx >> 2, cell_z = bz >> 2;
    int rel_x = bx & 3, rel_z = bz & 3;
    int cell_y = y_off / LEG_VBS;
    int rel_y = y_off - cell_y * LEG_VBS;
    ensure_cell(c, cell_x, cell_z);
    double v = interp4(c->main, rel_x, rel_y, rel_z, cell_y);
    double squeezy = lgl_squeeze(v);
    double noodle_n = lgl_noodle_child(&c->density, LYSH_NOODLE_N, bx, by, bz);
    double thick = interp4(c->noodle[0], rel_x, rel_y, rel_z, cell_y);
    double ridge_a = interp4(c->noodle[1], rel_x, rel_y, rel_z, cell_y);
    double ridge_b = interp4(c->noodle[2], rel_x, rel_y, rel_z, cell_y);
    double noodle = lgl_noodle_combine(noodle_n, thick, ridge_a, ridge_b);
    return mc_min(squeezy, noodle);
}
