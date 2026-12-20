/* Auto-generated from _scratch/java263/port_harness/noise_params_263.json (26.3 noise JSON). */
#ifndef NOISE_TABLE_263_H
#define NOISE_TABLE_263_H
#include <stdint.h>
typedef struct { int octave; double freq; float vf; } nz_octave_def;
typedef struct { const char *id; int n; const nz_octave_def *octs; } nz_def;
static const nz_octave_def NZ_OCTS_aquifer_barrier[] = {
    { -3, 0.125, 0.8333333333333331f },
};
static const nz_octave_def NZ_OCTS_aquifer_fluid_level_floodedness[] = {
    { -7, 0.0078125, 0.8333333333333331f },
};
static const nz_octave_def NZ_OCTS_aquifer_fluid_level_spread[] = {
    { -5, 0.03125, 0.8333333333333331f },
};
static const nz_octave_def NZ_OCTS_aquifer_lava[] = {
    { -1, 0.5, 0.8333333333333331f },
};
static const nz_octave_def NZ_OCTS_badlands_pillar[] = {
    { -2, 0.25, 0.7111111111111109f },
    { -1, 0.5, 0.35555555555555546f },
    { 0, 1.0, 0.17777777777777773f },
    { 1, 2.0, 0.08888888888888886f },
};
static const nz_octave_def NZ_OCTS_badlands_pillar_roof[] = {
    { -8, 0.00390625, 0.8333333333333331f },
};
static const nz_octave_def NZ_OCTS_badlands_surface[] = {
    { -6, 0.015625, 0.7142857142857144f },
    { -5, 0.03125, 0.3571428571428572f },
    { -4, 0.0625, 0.1785714285714286f },
};
static const nz_octave_def NZ_OCTS_calcite[] = {
    { -9, 0.001953125, 0.7111111111111109f },
    { -8, 0.00390625, 0.35555555555555546f },
    { -7, 0.0078125, 0.17777777777777773f },
    { -6, 0.015625, 0.08888888888888886f },
};
static const nz_octave_def NZ_OCTS_cave_cheese[] = {
    { -8, 0.00390625, 0.3710951656157135f },
    { -7, 0.0078125, 0.3710951656157135f },
    { -6, 0.015625, 0.3710951656157135f },
    { -5, 0.03125, 0.09277379140392837f },
    { -4, 0.0625, 0.09277379140392837f },
    { -3, 0.125, 0.023193447850982093f },
    { -1, 0.5, 0.011596723925491046f },
};
static const nz_octave_def NZ_OCTS_cave_entrance[] = {
    { -7, 0.0078125, 0.2857142857142858f },
    { -6, 0.015625, 0.1785714285714286f },
    { -5, 0.03125, 0.1785714285714286f },
};
static const nz_octave_def NZ_OCTS_cave_layer[] = {
    { -8, 0.00390625, 0.8333333333333331f },
};
static const nz_octave_def NZ_OCTS_clay_bands_offset[] = {
    { -8, 0.00390625, 0.8333333333333331f },
};
static const nz_octave_def NZ_OCTS_continentalness[] = {
    { -9, 0.001953125, 0.7514677103718198f },
    { -8, 0.00390625, 0.3757338551859099f },
    { -7, 0.0078125, 0.3757338551859099f },
    { -6, 0.015625, 0.18786692759295495f },
    { -5, 0.03125, 0.09393346379647748f },
    { -4, 0.0625, 0.02348336594911937f },
    { -3, 0.125, 0.011741682974559685f },
    { -2, 0.25, 0.005870841487279842f },
    { -1, 0.5, 0.002935420743639921f },
};
static const nz_octave_def NZ_OCTS_continentalness_large[] = {
    { -11, 0.00048828125, 0.7514677103718198f },
    { -10, 0.0009765625, 0.3757338551859099f },
    { -9, 0.001953125, 0.3757338551859099f },
    { -8, 0.00390625, 0.18786692759295495f },
    { -7, 0.0078125, 0.09393346379647748f },
    { -6, 0.015625, 0.02348336594911937f },
    { -5, 0.03125, 0.011741682974559685f },
    { -4, 0.0625, 0.005870841487279842f },
    { -3, 0.125, 0.002935420743639921f },
};
static const nz_octave_def NZ_OCTS_erosion[] = {
    { -9, 0.001953125, 0.7168458781362008f },
    { -8, 0.00390625, 0.3584229390681004f },
    { -6, 0.015625, 0.0896057347670251f },
    { -5, 0.03125, 0.04480286738351255f },
};
static const nz_octave_def NZ_OCTS_erosion_large[] = {
    { -11, 0.00048828125, 0.7168458781362008f },
    { -10, 0.0009765625, 0.3584229390681004f },
    { -8, 0.00390625, 0.0896057347670251f },
    { -7, 0.0078125, 0.04480286738351255f },
};
static const nz_octave_def NZ_OCTS_gravel[] = {
    { -8, 0.00390625, 0.7111111111111109f },
    { -7, 0.0078125, 0.35555555555555546f },
    { -6, 0.015625, 0.17777777777777773f },
    { -5, 0.03125, 0.08888888888888886f },
};
static const nz_octave_def NZ_OCTS_gravel_layer[] = {
    { -8, 0.00390625, 0.7514677103718198f },
    { -7, 0.0078125, 0.3757338551859099f },
    { -6, 0.015625, 0.18786692759295495f },
    { -5, 0.03125, 0.09393346379647748f },
    { 0, 1.0, 3.9138943248532284e-05f },
};
static const nz_octave_def NZ_OCTS_ice[] = {
    { -4, 0.0625, 0.7111111111111109f },
    { -3, 0.125, 0.35555555555555546f },
    { -2, 0.25, 0.17777777777777773f },
    { -1, 0.5, 0.08888888888888886f },
};
static const nz_octave_def NZ_OCTS_iceberg_pillar[] = {
    { -6, 0.015625, 0.7111111111111109f },
    { -5, 0.03125, 0.35555555555555546f },
    { -4, 0.0625, 0.17777777777777773f },
    { -3, 0.125, 0.08888888888888886f },
};
static const nz_octave_def NZ_OCTS_iceberg_pillar_roof[] = {
    { -3, 0.125, 0.8333333333333331f },
};
static const nz_octave_def NZ_OCTS_iceberg_surface[] = {
    { -6, 0.015625, 0.7142857142857144f },
    { -5, 0.03125, 0.3571428571428572f },
    { -4, 0.0625, 0.1785714285714286f },
};
static const nz_octave_def NZ_OCTS_jagged[] = {
    { -16, 1.52587890625e-05, 0.7843256933505071f },
    { -15, 3.0517578125e-05, 0.39216284667525353f },
    { -14, 6.103515625e-05, 0.19608142333762676f },
    { -13, 0.0001220703125, 0.09804071166881338f },
    { -12, 0.000244140625, 0.04902035583440669f },
    { -11, 0.00048828125, 0.024510177917203346f },
    { -10, 0.0009765625, 0.012255088958601673f },
    { -9, 0.001953125, 0.006127544479300836f },
    { -8, 0.00390625, 0.003063772239650418f },
    { -7, 0.0078125, 0.001531886119825209f },
    { -6, 0.015625, 0.0007659430599126045f },
    { -5, 0.03125, 0.0003829715299563023f },
    { -4, 0.0625, 0.00019148576497815114f },
    { -3, 0.125, 9.574288248907557e-05f },
    { -2, 0.25, 4.7871441244537784e-05f },
    { -1, 0.5, 2.3935720622268892e-05f },
};
static const nz_octave_def NZ_OCTS_nether_temperature[] = {
    { -7, 0.0078125, 0.7407407407407407f },
    { -6, 0.015625, 0.37037037037037035f },
};
static const nz_octave_def NZ_OCTS_nether_vegetation[] = {
    { -7, 0.0078125, 0.7407407407407407f },
    { -6, 0.015625, 0.37037037037037035f },
};
static const nz_octave_def NZ_OCTS_nether_state_selector[] = {
    { -4, 0.0625, 0.8333333333333331f },
};
static const nz_octave_def NZ_OCTS_nether_wart[] = {
    { -3, 0.125, 0.7111111111111112f },
    { 0, 1.0, 0.08000000000000002f },
};
static const nz_octave_def NZ_OCTS_netherrack[] = {
    { -3, 0.125, 0.7111111111111111f },
    { 0, 1.0, 0.031111111111111107f },
};
static const nz_octave_def NZ_OCTS_noodle[] = {
    { -8, 0.00390625, 0.8333333333333331f },
};
static const nz_octave_def NZ_OCTS_noodle_ridge_a[] = {
    { -7, 0.0078125, 0.8333333333333331f },
};
static const nz_octave_def NZ_OCTS_noodle_ridge_b[] = {
    { -7, 0.0078125, 0.8333333333333331f },
};
static const nz_octave_def NZ_OCTS_noodle_thickness[] = {
    { -8, 0.00390625, 0.8333333333333331f },
};
static const nz_octave_def NZ_OCTS_offset[] = {
    { -3, 0.125, 0.6666666666666665f },
    { -2, 0.25, 0.33333333333333326f },
    { -1, 0.5, 0.16666666666666663f },
};
static const nz_octave_def NZ_OCTS_ore_gap[] = {
    { -5, 0.03125, 0.8333333333333331f },
};
static const nz_octave_def NZ_OCTS_ore_vein_a[] = {
    { -7, 0.0078125, 0.8333333333333331f },
};
static const nz_octave_def NZ_OCTS_ore_vein_b[] = {
    { -7, 0.0078125, 0.8333333333333331f },
};
static const nz_octave_def NZ_OCTS_ore_veininess[] = {
    { -8, 0.00390625, 0.8333333333333331f },
};
static const nz_octave_def NZ_OCTS_packed_ice[] = {
    { -7, 0.0078125, 0.7111111111111109f },
    { -6, 0.015625, 0.35555555555555546f },
    { -5, 0.03125, 0.17777777777777773f },
    { -4, 0.0625, 0.08888888888888886f },
};
static const nz_octave_def NZ_OCTS_patch[] = {
    { -5, 0.03125, 0.7256235827664398f },
    { 0, 1.0, 0.0003023431594860166f },
};
static const nz_octave_def NZ_OCTS_pillar[] = {
    { -7, 0.0078125, 0.7407407407407407f },
    { -6, 0.015625, 0.37037037037037035f },
};
static const nz_octave_def NZ_OCTS_pillar_rareness[] = {
    { -8, 0.00390625, 0.8333333333333331f },
};
static const nz_octave_def NZ_OCTS_pillar_thickness[] = {
    { -8, 0.00390625, 0.8333333333333331f },
};
static const nz_octave_def NZ_OCTS_powder_snow[] = {
    { -6, 0.015625, 0.7111111111111109f },
    { -5, 0.03125, 0.35555555555555546f },
    { -4, 0.0625, 0.17777777777777773f },
    { -3, 0.125, 0.08888888888888886f },
};
static const nz_octave_def NZ_OCTS_ridge[] = {
    { -7, 0.0078125, 0.634920634920635f },
    { -6, 0.015625, 0.634920634920635f },
    { -5, 0.03125, 0.15873015873015875f },
};
static const nz_octave_def NZ_OCTS_small_patch[] = {
    { -3, 0.125, 2.5f },
};
static const nz_octave_def NZ_OCTS_soul_sand_layer[] = {
    { -8, 0.00390625, 0.7514677103718198f },
    { -7, 0.0078125, 0.3757338551859099f },
    { -6, 0.015625, 0.18786692759295495f },
    { -5, 0.03125, 0.09393346379647748f },
    { 0, 1.0, 3.9138943248532284e-05f },
};
static const nz_octave_def NZ_OCTS_spaghetti_2d[] = {
    { -7, 0.0078125, 0.8333333333333331f },
};
static const nz_octave_def NZ_OCTS_spaghetti_2d_elevation[] = {
    { -8, 0.00390625, 0.8333333333333331f },
};
static const nz_octave_def NZ_OCTS_spaghetti_2d_modulator[] = {
    { -11, 0.00048828125, 0.8333333333333331f },
};
static const nz_octave_def NZ_OCTS_spaghetti_2d_thickness[] = {
    { -11, 0.00048828125, 0.8333333333333331f },
};
static const nz_octave_def NZ_OCTS_spaghetti_3d_1[] = {
    { -7, 0.0078125, 0.8333333333333331f },
};
static const nz_octave_def NZ_OCTS_spaghetti_3d_2[] = {
    { -7, 0.0078125, 0.8333333333333331f },
};
static const nz_octave_def NZ_OCTS_spaghetti_3d_rarity[] = {
    { -11, 0.00048828125, 0.8333333333333331f },
};
static const nz_octave_def NZ_OCTS_spaghetti_3d_thickness[] = {
    { -8, 0.00390625, 0.8333333333333331f },
};
static const nz_octave_def NZ_OCTS_spaghetti_roughness[] = {
    { -5, 0.03125, 0.8333333333333331f },
};
static const nz_octave_def NZ_OCTS_spaghetti_roughness_modulator[] = {
    { -8, 0.00390625, 0.8333333333333331f },
};
static const nz_octave_def NZ_OCTS_sulfur_cave_gradient[] = {
    { -5, 0.03125, 0.7142857142857144f },
    { -3, 0.125, 0.1785714285714286f },
};
static const nz_octave_def NZ_OCTS_surface[] = {
    { -6, 0.015625, 0.7142857142857144f },
    { -5, 0.03125, 0.3571428571428572f },
    { -4, 0.0625, 0.1785714285714286f },
};
static const nz_octave_def NZ_OCTS_surface_secondary[] = {
    { -6, 0.015625, 0.711111111111111f },
    { -5, 0.03125, 0.3555555555555555f },
    { -3, 0.125, 0.08888888888888888f },
};
static const nz_octave_def NZ_OCTS_surface_swamp[] = {
    { -2, 0.25, 0.8333333333333331f },
};
static const nz_octave_def NZ_OCTS_temperature[] = {
    { -10, 0.0009765625, 0.9523809523809524f },
    { -8, 0.00390625, 0.15873015873015872f },
};
static const nz_octave_def NZ_OCTS_temperature_large[] = {
    { -12, 0.000244140625, 0.9523809523809524f },
    { -10, 0.0009765625, 0.15873015873015872f },
};
static const nz_octave_def NZ_OCTS_vegetation[] = {
    { -8, 0.00390625, 0.5643738977072308f },
    { -7, 0.0078125, 0.2821869488536154f },
};
static const nz_octave_def NZ_OCTS_vegetation_large[] = {
    { -10, 0.0009765625, 0.5643738977072308f },
    { -9, 0.001953125, 0.2821869488536154f },
};
static const nz_def NZ_TABLE[] = {
    { "aquifer_barrier", 1, NZ_OCTS_aquifer_barrier },
    { "aquifer_fluid_level_floodedness", 1, NZ_OCTS_aquifer_fluid_level_floodedness },
    { "aquifer_fluid_level_spread", 1, NZ_OCTS_aquifer_fluid_level_spread },
    { "aquifer_lava", 1, NZ_OCTS_aquifer_lava },
    { "badlands_pillar", 4, NZ_OCTS_badlands_pillar },
    { "badlands_pillar_roof", 1, NZ_OCTS_badlands_pillar_roof },
    { "badlands_surface", 3, NZ_OCTS_badlands_surface },
    { "calcite", 4, NZ_OCTS_calcite },
    { "cave_cheese", 7, NZ_OCTS_cave_cheese },
    { "cave_entrance", 3, NZ_OCTS_cave_entrance },
    { "cave_layer", 1, NZ_OCTS_cave_layer },
    { "clay_bands_offset", 1, NZ_OCTS_clay_bands_offset },
    { "continentalness", 9, NZ_OCTS_continentalness },
    { "continentalness_large", 9, NZ_OCTS_continentalness_large },
    { "erosion", 4, NZ_OCTS_erosion },
    { "erosion_large", 4, NZ_OCTS_erosion_large },
    { "gravel", 4, NZ_OCTS_gravel },
    { "gravel_layer", 5, NZ_OCTS_gravel_layer },
    { "ice", 4, NZ_OCTS_ice },
    { "iceberg_pillar", 4, NZ_OCTS_iceberg_pillar },
    { "iceberg_pillar_roof", 1, NZ_OCTS_iceberg_pillar_roof },
    { "iceberg_surface", 3, NZ_OCTS_iceberg_surface },
    { "jagged", 16, NZ_OCTS_jagged },
    { "nether/temperature", 2, NZ_OCTS_nether_temperature },
    { "nether/vegetation", 2, NZ_OCTS_nether_vegetation },
    { "nether_state_selector", 1, NZ_OCTS_nether_state_selector },
    { "nether_wart", 2, NZ_OCTS_nether_wart },
    { "netherrack", 2, NZ_OCTS_netherrack },
    { "noodle", 1, NZ_OCTS_noodle },
    { "noodle_ridge_a", 1, NZ_OCTS_noodle_ridge_a },
    { "noodle_ridge_b", 1, NZ_OCTS_noodle_ridge_b },
    { "noodle_thickness", 1, NZ_OCTS_noodle_thickness },
    { "offset", 3, NZ_OCTS_offset },
    { "ore_gap", 1, NZ_OCTS_ore_gap },
    { "ore_vein_a", 1, NZ_OCTS_ore_vein_a },
    { "ore_vein_b", 1, NZ_OCTS_ore_vein_b },
    { "ore_veininess", 1, NZ_OCTS_ore_veininess },
    { "packed_ice", 4, NZ_OCTS_packed_ice },
    { "patch", 2, NZ_OCTS_patch },
    { "pillar", 2, NZ_OCTS_pillar },
    { "pillar_rareness", 1, NZ_OCTS_pillar_rareness },
    { "pillar_thickness", 1, NZ_OCTS_pillar_thickness },
    { "powder_snow", 4, NZ_OCTS_powder_snow },
    { "ridge", 3, NZ_OCTS_ridge },
    { "small_patch", 1, NZ_OCTS_small_patch },
    { "soul_sand_layer", 5, NZ_OCTS_soul_sand_layer },
    { "spaghetti_2d", 1, NZ_OCTS_spaghetti_2d },
    { "spaghetti_2d_elevation", 1, NZ_OCTS_spaghetti_2d_elevation },
    { "spaghetti_2d_modulator", 1, NZ_OCTS_spaghetti_2d_modulator },
    { "spaghetti_2d_thickness", 1, NZ_OCTS_spaghetti_2d_thickness },
    { "spaghetti_3d_1", 1, NZ_OCTS_spaghetti_3d_1 },
    { "spaghetti_3d_2", 1, NZ_OCTS_spaghetti_3d_2 },
    { "spaghetti_3d_rarity", 1, NZ_OCTS_spaghetti_3d_rarity },
    { "spaghetti_3d_thickness", 1, NZ_OCTS_spaghetti_3d_thickness },
    { "spaghetti_roughness", 1, NZ_OCTS_spaghetti_roughness },
    { "spaghetti_roughness_modulator", 1, NZ_OCTS_spaghetti_roughness_modulator },
    { "sulfur_cave_gradient", 2, NZ_OCTS_sulfur_cave_gradient },
    { "surface", 3, NZ_OCTS_surface },
    { "surface_secondary", 3, NZ_OCTS_surface_secondary },
    { "surface_swamp", 1, NZ_OCTS_surface_swamp },
    { "temperature", 2, NZ_OCTS_temperature },
    { "temperature_large", 2, NZ_OCTS_temperature_large },
    { "vegetation", 2, NZ_OCTS_vegetation },
    { "vegetation_large", 2, NZ_OCTS_vegetation_large },
};
#define NZ_TABLE_N 64
#endif
