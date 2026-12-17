cmake_minimum_required(VERSION 3.16)
project(sword_of_aragon C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Portable core: no platform code, safe to build for tvOS, iOS, macOS, Linux, Windows.
add_library(soa STATIC
    src/data.c src/exedata.c src/text.c src/state.c src/script.c src/month.c src/army.c src/units.c src/battle.c src/world.c)
target_include_directories(soa PUBLIC include)
if(NOT MSVC)
    target_compile_options(soa PRIVATE -Wall -Wextra)
    target_link_libraries(soa PUBLIC m)
endif()

# Text test driver (desktop only)
option(SOA_BUILD_CLI "Build the text-mode test driver" ON)
if(SOA_BUILD_CLI AND NOT CMAKE_SYSTEM_NAME STREQUAL "tvOS" AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
    add_executable(soa_cli cli/soa_cli.c)
    target_link_libraries(soa_cli PRIVATE soa)
endif()

# The front end: software-drawn screens shared by every platform
add_library(soa_fe STATIC frontend/fe.c frontend/gfx.c frontend/battle_ui.c frontend/units_ui.c)
target_include_directories(soa_fe PUBLIC frontend)
target_link_libraries(soa_fe PUBLIC soa)

# Headless front end for tests (desktop only)
if(SOA_BUILD_CLI AND NOT CMAKE_SYSTEM_NAME STREQUAL "tvOS" AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
    add_executable(soa_headless frontend/plat_headless.c)
    target_link_libraries(soa_headless PRIVATE soa_fe)
endif()

# The game with SDL2 (desktop and tvOS). Off by default so the core builds anywhere.
option(SOA_BUILD_SDL "Build the SDL2 game" OFF)
if(SOA_BUILD_SDL)
    find_package(SDL2 REQUIRED)
    add_executable(soa_game MACOSX_BUNDLE frontend/plat_sdl2.c)
    if(TARGET SDL2::SDL2main)
        target_link_libraries(soa_game PRIVATE SDL2::SDL2main)
    endif()
    target_link_libraries(soa_game PRIVATE soa_fe SDL2::SDL2)
endif()
