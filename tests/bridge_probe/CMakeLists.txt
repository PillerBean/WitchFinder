cmake_minimum_required(VERSION 3.21)
project(wf_bridge_probe LANGUAGES C CXX)

# Headless QmlBridge regression probe (v0.5.14 APP-18 test gap).
#
# This is an independent small CMake project: it is NOT part of the product
# build (the root CMakeLists.txt is untouched).  It compiles the current
# src/ui/qml_bridge.cpp (plus i18n / resource monitor) against an existing GUI
# build's static libraries and runs each scenario in its own process with
# QGuiApplication on the offscreen platform -- no window is ever created.
#
# Normally driven by tests/test_bridge_probe.ps1, which also isolates/restores
# QSettings, env and the OpenCL cache.  Manual invocation:
#
#   cmake -S tests/bridge_probe -B build-bridge-v0514 -G "Visual Studio 18 2026" -A x64 ^
#         -DWF_APP_BUILD=<repo>/build-app-v0514 ^
#         -DCMAKE_PREFIX_PATH=C:/Qt/6.11.2/msvc2022_64
#   cmake --build build-bridge-v0514 --config Release --target wf_bridge_probe
#
# WF_APP_BUILD must point at a GUI CMake build directory containing
#   Release/{witchfinder_app,witchfinder_core,witchfinder_cubiomes_port,witchfinder_java263}.lib
#   bin/Release/WitchFinderBedrock.dll
#   bin/Release/i18n/*.qm   (copied next to the probe so I18n::load works)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)

if(NOT WF_APP_BUILD)
  message(FATAL_ERROR "WF_APP_BUILD must point to the GUI CMake build directory (see tests/test_bridge_probe.ps1).")
endif()
get_filename_component(WF_APP_BUILD "${WF_APP_BUILD}" ABSOLUTE)
get_filename_component(WF_REPO "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network)

add_executable(wf_bridge_probe
    main.cpp
    "${WF_REPO}/src/ui/qml_bridge.cpp"
    "${WF_REPO}/src/ui/qml_bridge.h"
    "${WF_REPO}/src/ui/i18n.cpp"
    "${WF_REPO}/src/ui/i18n.h"
    "${WF_REPO}/src/ui/resource_monitor.cpp"
    "${WF_REPO}/src/ui/resource_monitor.h"
)
target_include_directories(wf_bridge_probe PRIVATE "${WF_REPO}/src")
if(MSVC)
    target_compile_options(wf_bridge_probe PRIVATE /utf-8 /W3 /fp:precise)
endif()
target_link_libraries(wf_bridge_probe PRIVATE
    "${WF_APP_BUILD}/Release/witchfinder_app.lib"
    "${WF_APP_BUILD}/Release/witchfinder_core.lib"
    "${WF_APP_BUILD}/Release/witchfinder_cubiomes_port.lib"
    "${WF_APP_BUILD}/Release/witchfinder_java263.lib"
    "${WF_APP_BUILD}/bin/Release/WitchFinderBedrock.lib"
    Qt6::Core
    Qt6::Gui
    Qt6::Network
    pdh
)
set_target_properties(wf_bridge_probe PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

# Runtime dependencies next to the probe exe: the Bedrock worldgen DLL (loaded
# by the native search path) and the compiled translations (I18n::load walks up
# from the exe directory looking for i18n/<locale>.qm).
add_custom_command(TARGET wf_bridge_probe POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${WF_APP_BUILD}/bin/Release/WitchFinderBedrock.dll"
            "$<TARGET_FILE_DIR:wf_bridge_probe>/WitchFinderBedrock.dll"
    VERBATIM
)
if(EXISTS "${WF_APP_BUILD}/bin/Release/i18n")
    add_custom_command(TARGET wf_bridge_probe POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
                "${WF_APP_BUILD}/bin/Release/i18n"
                "$<TARGET_FILE_DIR:wf_bridge_probe>/i18n"
        VERBATIM
    )
endif()
