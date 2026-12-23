cmake_minimum_required(VERSION 3.16)
project(sword_of_aragon C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(SOA_APPLE_MOBILE OFF)
if(CMAKE_SYSTEM_NAME STREQUAL "tvOS" OR CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set(SOA_APPLE_MOBILE ON)
endif()

# Portable core: no platform code, safe to build for tvOS, iOS, macOS, Linux, Windows.
add_library(soa STATIC
    src/data.c src/exedata.c src/text.c src/state.c src/script.c src/month.c src/army.c
    src/units.c src/battle.c src/world.c src/pics.c src/render.c src/sound.c)
target_include_directories(soa PUBLIC include PRIVATE src)
if(NOT MSVC)
    target_compile_options(soa PRIVATE -Wall -Wextra)
    target_link_libraries(soa PUBLIC m)
endif()

# The front end: software-drawn screens shared by every platform
add_library(soa_fe STATIC frontend/fe.c frontend/gfx.c frontend/battle_ui.c frontend/units_ui.c frontend/tutorial.c frontend/modern.c)
target_include_directories(soa_fe PUBLIC frontend)
target_link_libraries(soa_fe PUBLIC soa)

# Desktop test drivers
option(SOA_BUILD_CLI "Build the text-mode and headless test drivers" ON)
if(SOA_BUILD_CLI AND NOT SOA_APPLE_MOBILE)
    add_executable(soa_cli cli/soa_cli.c)
    target_link_libraries(soa_cli PRIVATE soa)
    add_executable(soa_headless frontend/plat_headless.c)
    target_link_libraries(soa_headless PRIVATE soa_fe)
endif()

# The game with SDL2 (desktop, macOS, tvOS). Off by default so the core builds anywhere.
#   SOA_SDL_SOURCE  a checkout of SDL2's source (tools/fetch_sdl.sh): built along with
#                   the game, which is how the tvOS build gets it. Otherwise
#                   find_package(SDL2) is used (desktop: brew install sdl2).
#   SOA_GAME_DIR    your own Sword of Aragon folder (the one holding SWORD.EXE). For
#                   tvOS and iOS it is copied into the app as "game"; the files are
#                   never part of this repository.
option(SOA_BUILD_SDL "Build the SDL2 game" OFF)
set(SOA_SDL_SOURCE "" CACHE PATH "SDL2 source tree to build with the game")
set(SOA_GAME_DIR "" CACHE PATH "Your Sword of Aragon game folder, bundled into the tvOS/iOS app")
set(SOA_BUNDLE_ID "com.example.swordofaragon" CACHE STRING "App bundle identifier")
set(SOA_TEAM_ID "" CACHE STRING "Apple development team ID for signing (tvOS/iOS)")

if(SOA_BUILD_SDL)
    if(SOA_SDL_SOURCE)
        set(SDL_SHARED OFF CACHE BOOL "" FORCE)
        set(SDL_STATIC ON CACHE BOOL "" FORCE)
        set(SDL_TEST OFF CACHE BOOL "" FORCE)
        add_subdirectory(${SOA_SDL_SOURCE} sdl2 EXCLUDE_FROM_ALL)
        set(SOA_SDL_LIB SDL2::SDL2-static)
    else()
        find_package(SDL2 REQUIRED)
        set(SOA_SDL_LIB SDL2::SDL2)
    endif()

    add_executable(soa_game MACOSX_BUNDLE frontend/plat_sdl2.c)
    if(TARGET SDL2::SDL2main)
        target_link_libraries(soa_game PRIVATE SDL2::SDL2main)
    endif()
    target_link_libraries(soa_game PRIVATE soa_fe ${SOA_SDL_LIB})
    set_target_properties(soa_game PROPERTIES OUTPUT_NAME "SwordOfAragon")

    if(APPLE)
        set(MACOSX_BUNDLE_BUNDLE_NAME "Sword of Aragon")
        set(MACOSX_BUNDLE_GUI_IDENTIFIER ${SOA_BUNDLE_ID})
        set(MACOSX_BUNDLE_SHORT_VERSION_STRING "0.1")
        set(MACOSX_BUNDLE_BUNDLE_VERSION "1")
        set_target_properties(soa_game PROPERTIES
            MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/platform/apple/Info.plist.in
            XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER ${SOA_BUNDLE_ID}
            XCODE_ATTRIBUTE_CODE_SIGN_STYLE "Automatic")
        if(SOA_TEAM_ID)
            set_target_properties(soa_game PROPERTIES XCODE_ATTRIBUTE_DEVELOPMENT_TEAM ${SOA_TEAM_ID})
        endif()
        if(CMAKE_SYSTEM_NAME STREQUAL "tvOS")
            set_target_properties(soa_game PROPERTIES XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "3")
        elseif(CMAKE_SYSTEM_NAME STREQUAL "iOS")
            set_target_properties(soa_game PROPERTIES XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2")
        endif()
        # SDL2 on Apple needs these frameworks when linked statically
        foreach(fw Foundation CoreFoundation CoreGraphics CoreAudio AudioToolbox AVFoundation
                   GameController CoreHaptics Metal QuartzCore UIKit CoreMotion CoreBluetooth)
            if(SOA_APPLE_MOBILE OR NOT fw STREQUAL "UIKit")
                target_link_libraries(soa_game PRIVATE "-framework ${fw}")
            endif()
        endforeach()
    endif()

    # Your game files, copied into the app as "game" (plat_sdl2.c looks there)
    if(SOA_GAME_DIR)
        if(APPLE)
            add_custom_command(TARGET soa_game POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_directory ${SOA_GAME_DIR}
                        "$<TARGET_BUNDLE_CONTENT_DIR:soa_game>/game"
                COMMENT "Copying your Sword of Aragon files into the app")
        else()
            add_custom_command(TARGET soa_game POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_directory ${SOA_GAME_DIR}
                        "$<TARGET_FILE_DIR:soa_game>/game")
        endif()
    endif()
endif()
