cmake_minimum_required(VERSION 3.13)
project(CPUSpeed C)

# The CPU Speed control panel's two PowerPC parts:
#   cpuspeed_resident.pef  the resident driver. Keyboard Light's shape: a native driver whose main is DoDriverIO
#                          (patched after MakePEF), exporting DoDriverIO + TheDriverDescription + InstallMe, so
#                          InstallDriverFromMemory can make it resident;
#   cpuspeed_app.pef       the panel's window, an application (the 'APPC' file's data fork), linked as Retro68's
#                          add_application links one.
# The 68K INIT and the Rez packing are build-cpuspeed.sh's.
#
#   cmake -B build/ppc -DCMAKE_TOOLCHAIN_FILE=$HOME/Retro68-build/toolchain/powerpc-apple-macos/cmake/retroppc.toolchain.cmake
#   cmake --build build/ppc --target cpuspeed_pef cpuspeed_app_pef

add_library(CPUSpeedResident SHARED cpuspeed_resident.c)
target_compile_options(CPUSpeedResident PRIVATE -O2 -Wall -Wextra -Wno-multichar -Wno-unused-parameter)
set_target_properties(CPUSpeedResident PROPERTIES
    LINK_FLAGS "-Wl,-bE:${CMAKE_CURRENT_SOURCE_DIR}/cpuspeed_resident.exp")
target_link_libraries(CPUSpeedResident
    NameRegistryLib DriverServicesLib DriverLoaderLib InterfaceLib)

set(PATCH_MAIN ${CMAKE_CURRENT_SOURCE_DIR}/../../scripts/patch-pef-main.py)
add_custom_command(OUTPUT cpuspeed_resident.pef
    COMMAND ${MAKE_PEF} libCPUSpeedResident.so -o cpuspeed_resident.pef
    COMMAND /usr/bin/env python3 -I ${PATCH_MAIN} cpuspeed_resident.pef DoDriverIO
    DEPENDS CPUSpeedResident ${PATCH_MAIN}
    COMMENT "MakePEF + main->DoDriverIO -> cpuspeed_resident.pef")
add_custom_target(cpuspeed_pef ALL DEPENDS cpuspeed_resident.pef)

add_executable(CPUSpeedApp cpuspeed_app.c)
target_compile_options(CPUSpeedApp PRIVATE -O2 -Wall -Wextra -Wno-multichar)
set_target_properties(CPUSpeedApp PROPERTIES OUTPUT_NAME cpuspeed_app.xcoff)
# AppearanceLib (0.1d2): the About window's theme calls (GetThemeBrushAsColor, SetThemeWindowBackground,
# SetControlData) are not in InterfaceLib, as for the AirPort Extreme panel.
target_link_libraries(CPUSpeedApp PRIVATE AppearanceLib)
add_custom_command(OUTPUT cpuspeed_app.pef
    COMMAND ${MAKE_PEF} cpuspeed_app.xcoff -o cpuspeed_app.pef
    DEPENDS CPUSpeedApp
    COMMENT "MakePEF -> cpuspeed_app.pef")
add_custom_target(cpuspeed_app_pef ALL DEPENDS cpuspeed_app.pef)
