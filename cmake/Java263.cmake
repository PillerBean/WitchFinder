# Java 26.3 exact terrain / start-gate / HPos port (C11 + C++ wrapper).
# Fixed-seed precision matters: no fast-math / FP contraction, float32 density
# is compiled as C (with /fp:precise on MSVC and -ffp-contract=off elsewhere).
set(JAVA263_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src/core/worldgen/java263")
set(JAVA_LEGACY_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src/core/worldgen/java_legacy")

add_library(witchfinder_java263 STATIC
    "${JAVA263_DIR}/rng.c"
    "${JAVA263_DIR}/noise263.c"
    "${JAVA263_DIR}/density263.c"
    "${JAVA263_DIR}/spline.c"
    "${JAVA263_DIR}/aquifer263.c"
    "${JAVA263_DIR}/carver263.c"
    "${JAVA263_DIR}/surface263.c"
    "${JAVA263_DIR}/spread263.c"
    "${JAVA263_DIR}/gate263.c"
    "${JAVA263_DIR}/biome_lookup_263.c"
    "${JAVA263_DIR}/biome_lookup_262.c"
    "${JAVA263_DIR}/biome_lookup_264.c"
    "${JAVA263_DIR}/biome_lookup_215.c"
    "${JAVA263_DIR}/biome_lookup_21wd.c"
    "${JAVA263_DIR}/biome_lookup_20.c"
    "${JAVA263_DIR}/biome_lookup_18.c"
    "${JAVA263_DIR}/biome_lookup_192.c"
    "${JAVA263_DIR}/biome_lookup_194.c"
    "${JAVA263_DIR}/biome_lookup_120.c"
    "${JAVA263_DIR}/biome_tree_export.c"
    "${JAVA263_DIR}/java263_zoom.c"
    "${JAVA263_DIR}/height263.c"
    "${JAVA263_DIR}/java263_predictor.cpp"
    "${JAVA263_DIR}/early/java263_early.c"
    "${JAVA263_DIR}/early/mineshaft263.c"
    "${JAVA_LEGACY_DIR}/legacy_noise.c"
    "${JAVA_LEGACY_DIR}/legacy_rng.c"
    "${JAVA_LEGACY_DIR}/legacy_spline.c"
    "${JAVA_LEGACY_DIR}/legacy_terrain.c"
    "${JAVA_LEGACY_DIR}/legacy_core_density.c"
    "${JAVA_LEGACY_DIR}/legacy_caves.c"
    "${JAVA_LEGACY_DIR}/legacy_interp_noise.c"
    "${JAVA_LEGACY_DIR}/legacy_density.c"
)
target_include_directories(witchfinder_java263 PUBLIC "${JAVA263_DIR}")
target_include_directories(witchfinder_java263 PRIVATE "${JAVA_LEGACY_DIR}")
target_include_directories(witchfinder_java263 PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/reference/cubiomes"
    "${CMAKE_CURRENT_SOURCE_DIR}/reference/cubiomes/features")
if(MSVC)
    target_compile_definitions(witchfinder_java263 PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_options(witchfinder_java263 PRIVATE /W0 /O2 /fp:precise /utf-8)
else()
    target_compile_options(witchfinder_java263 PRIVATE -O2 -ffp-contract=off -fno-fast-math -w)
endif()
if(NOT WIN32)
    target_link_libraries(witchfinder_java263 PUBLIC m)
endif()
