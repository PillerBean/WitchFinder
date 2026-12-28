cmake_minimum_required(VERSION 3.21)

project(WitchFinder VERSION 0.5.15 LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

option(WITCHFINDER_BUILD_GUI "Build the Qt 6 QML desktop application" ON)
option(WITCHFINDER_BUILD_TESTS "Build native tests" ON)

# ---------------------------------------------------------------------------
# cubiomes algorithm port (MIT; see src/core/worldgen/cubiomes_port/PORT_NOTES.md)
# v0.3: the Java port is compiled as C++20 translation units (C-style faithful
# math, C++ language); reference/cubiomes is a read-only reference and NOT built.
# ---------------------------------------------------------------------------
set(CUBIOMES_PORT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src/core/worldgen/cubiomes_port")
add_library(witchfinder_cubiomes_port STATIC
    "${CUBIOMES_PORT_DIR}/biomes.cpp"
    "${CUBIOMES_PORT_DIR}/biomenoise.cpp"
    "${CUBIOMES_PORT_DIR}/generator.cpp"
    "${CUBIOMES_PORT_DIR}/layers.cpp"
    "${CUBIOMES_PORT_DIR}/noise.cpp"
    "${CUBIOMES_PORT_DIR}/terrainnoise.cpp"
    "${CUBIOMES_PORT_DIR}/sin.cpp"
    "${CUBIOMES_PORT_DIR}/xrms.cpp"
)
target_include_directories(witchfinder_cubiomes_port PUBLIC "${CUBIOMES_PORT_DIR}")
if(MSVC)
  target_compile_definitions(witchfinder_cubiomes_port PRIVATE _CRT_SECURE_NO_WARNINGS)
  target_compile_options(witchfinder_cubiomes_port PRIVATE /W0 /fp:precise /source-charset:utf-8)
else()
  target_compile_options(witchfinder_cubiomes_port PRIVATE -O2 -ffp-contract=off -w)
endif()

# ---------------------------------------------------------------------------
# Bedrock cubiomes port (MIT) — isolated DLL; exports only wf_bedrock_*.
# It shares C global symbol names with the Java port, so it must stay a
# separate shared library. See cmake/Bedrock.cmake and VENDORED.md.
# ---------------------------------------------------------------------------
include(cmake/Bedrock.cmake)

# ---------------------------------------------------------------------------
# Native Java 26.3/26.2/1.21.x/26.4 terrain / start gate / HPos port.
# Isolated static library (see docs/research/v0.3.3-*.md).
# ---------------------------------------------------------------------------
include(cmake/Java263.cmake)

# ---------------------------------------------------------------------------
# core: pure C++20, no Qt
# ---------------------------------------------------------------------------
add_library(witchfinder_core STATIC
  src/core/model/types.cpp
  src/core/worldgen/version_registry.cpp
  src/core/worldgen/cubiomes_adapter.cpp
  src/core/worldgen/bedrock_adapter.cpp
  src/core/worldgen/world_gen_factory.cpp
  src/core/worldgen/biome_palette.cpp
  src/core/worldgen/biome_map.cpp
  src/core/search/bedrock_mechanics.cpp
  src/core/search/bedrock_coverage.cpp
  src/core/search/java263_search.cpp
  src/core/search/search_engine.cpp
  src/core/gpu/java263_opencl.cpp
)
target_include_directories(witchfinder_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_include_directories(witchfinder_core PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/third_party/opencl")
target_link_libraries(witchfinder_core PUBLIC
  witchfinder_cubiomes_port
  WitchFinderBedrock
  witchfinder_java263
)
find_package(Threads REQUIRED)
target_link_libraries(witchfinder_core PUBLIC Threads::Threads)
if(MSVC)
  target_compile_options(witchfinder_core PRIVATE /W4 /utf-8 /fp:precise)
else()
  target_compile_options(witchfinder_core PRIVATE -Wall -Wextra -O2)
endif()

# ---------------------------------------------------------------------------
# app: application/use-case layer, also no Qt
# ---------------------------------------------------------------------------
add_library(witchfinder_app STATIC
  src/app/log_bus.cpp
  src/app/search_job.cpp
)
target_link_libraries(witchfinder_app PUBLIC witchfinder_core)
if(MSVC)
  target_compile_options(witchfinder_app PRIVATE /W4 /utf-8 /fp:precise)
else()
  target_compile_options(witchfinder_app PRIVATE -Wall -Wextra -O2)
endif()

# ---------------------------------------------------------------------------
# Tests (console, no Qt)
# ---------------------------------------------------------------------------
if(WITCHFINDER_BUILD_TESTS AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_core.cpp")
  enable_testing()
  add_executable(witchfinder_tests tests/test_core.cpp)
  target_link_libraries(witchfinder_tests PRIVATE witchfinder_app)
  set_target_properties(witchfinder_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
  )
  witchfinder_bedrock_copy_dll(witchfinder_tests)
  if(MSVC)
    target_compile_options(witchfinder_tests PRIVATE /utf-8 /W3)
  endif()
  add_test(NAME witchfinder_core_tests COMMAND witchfinder_tests)

  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/worldtype_probe.cpp")
    add_executable(witchfinder_worldtype_probe tests/worldtype_probe.cpp)
    target_link_libraries(witchfinder_worldtype_probe PRIVATE witchfinder_app)
    set_target_properties(witchfinder_worldtype_probe PROPERTIES
      RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    )
    witchfinder_bedrock_copy_dll(witchfinder_worldtype_probe)
    if(MSVC)
      target_compile_options(witchfinder_worldtype_probe PRIVATE /utf-8 /W3)
    endif()
  endif()

  add_executable(witchfinder_java263_probe tests/java263_probe.cpp)
  target_link_libraries(witchfinder_java263_probe PRIVATE witchfinder_java263)
  set_target_properties(witchfinder_java263_probe PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
  )
  if(MSVC)
    target_compile_options(witchfinder_java263_probe PRIVATE /utf-8 /W3 /fp:precise)
  endif()
  add_test(NAME witchfinder_java263_probe_selftest COMMAND witchfinder_java263_probe --selftest)

  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/version_terrain_probe.cpp")
    add_executable(witchfinder_version_terrain_probe tests/version_terrain_probe.cpp)
    target_link_libraries(witchfinder_version_terrain_probe PRIVATE witchfinder_core)
    set_target_properties(witchfinder_version_terrain_probe PROPERTIES
      RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    )
    if(MSVC)
      target_compile_options(witchfinder_version_terrain_probe PRIVATE /utf-8 /W3 /fp:precise)
    endif()
  endif()

  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/version_search_probe.cpp")
    add_executable(witchfinder_version_search_probe tests/version_search_probe.cpp)
    target_link_libraries(witchfinder_version_search_probe PRIVATE witchfinder_core)
    set_target_properties(witchfinder_version_search_probe PROPERTIES
      RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    )
    if(MSVC)
      target_compile_options(witchfinder_version_search_probe PRIVATE /utf-8 /W3 /fp:precise)
    endif()
  endif()

  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/bedrock_coverage_probe.cpp")
    add_executable(witchfinder_coverage_probe tests/bedrock_coverage_probe.cpp)
    target_link_libraries(witchfinder_coverage_probe PRIVATE witchfinder_core)
    set_target_properties(witchfinder_coverage_probe PROPERTIES
      RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    )
    if(MSVC)
      target_compile_options(witchfinder_coverage_probe PRIVATE /utf-8 /W3)
    endif()
    witchfinder_bedrock_copy_dll(witchfinder_coverage_probe)
    add_test(NAME witchfinder_bedrock_coverage_probe COMMAND witchfinder_coverage_probe)
  endif()
endif()

# ---------------------------------------------------------------------------
# Qt 6 QML desktop application (WitchFinder v0.3)
# ---------------------------------------------------------------------------
if(WITCHFINDER_BUILD_GUI)
  include(cmake/QmlUi.cmake)
  if(TARGET WitchFinderApp)
    witchfinder_bedrock_copy_dll(WitchFinderApp)
  endif()
endif()
