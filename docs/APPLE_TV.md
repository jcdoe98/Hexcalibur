# Building for Apple TV

Everything here was written without a Mac, so expect a round of fixes the first time.
What is known to work: the core, the front end and the CMake build on Linux; the SDL
platform file (`frontend/plat_sdl2.c`) type-checks against SDL 2.30's API.

## What you need
- A Mac with Xcode (and its tvOS platform) and CMake (`brew install cmake`).
- Your Sword of Aragon folder: the one holding SWORD.EXE, ARAGON.EXE, HEXWAR.EXE, the
  *.BIN pictures, the script files and TERRAIN (the GOG install has them). It is copied
  into your own build of the app and never into this repository.
- For a real Apple TV: your (free or paid) Apple developer team ID, and the Apple TV
  paired with Xcode (Xcode > Window > Devices and Simulators).

## Quick check on the Mac first
    brew install sdl2
    make soa
    ./soa "/path/to/Sword of Aragon"
Arrow keys move, Enter is OK, Escape is Back, Tab (or M) is the menu.

## The tvOS app
    tools/fetch_sdl.sh                       # SDL2's source into third_party/SDL
    cmake -S . -B build-tvos -G Xcode \
        -DCMAKE_SYSTEM_NAME=tvOS -DCMAKE_OSX_DEPLOYMENT_TARGET=15.0 \
        -DSOA_BUILD_SDL=ON -DSOA_SDL_SOURCE=third_party/SDL \
        -DSOA_GAME_DIR="/path/to/Sword of Aragon" \
        -DSOA_TEAM_ID=YOURTEAMID -DSOA_BUNDLE_ID=com.yourname.swordofaragon
    open build-tvos/sword_of_aragon.xcodeproj
Pick the `soa_game` scheme and your Apple TV (or an Apple TV simulator) and Run. For the
simulator from the command line add `-DCMAKE_OSX_SYSROOT=appletvsimulator`.

## Controls (Siri Remote or a game controller)
| | Siri Remote | controller |
|---|---|---|
| move the cursor | swipe / click the edges | D-pad |
| OK | click the centre | A |
| Back | Menu (Back) | B |
| game / battle menu | Play/Pause | X, Y or Start |

## Things likely to need attention
- **SDL2 with CMake on tvOS.** SDL 2.30's CMake build supports tvOS, but if it fails,
  use SDL's own Xcode project instead (`third_party/SDL/Xcode/SDL/SDL.xcodeproj`,
  target "Static Library-tvOS") and link the game to that library.
- **Where saves go.** SDL_GetPrefPath on tvOS points into the app's Caches, which tvOS
  may clear when space runs short. If saves vanish, the fix is to keep them in iCloud's
  key-value store (a save is about 30 KB: .HS, .HR, .HT and the .HI chronicle).
- **App icons.** tvOS wants a layered App Icon and a Top Shelf image to install from
  the App Store; running from Xcode on your own Apple TV works without them, with a
  warning. There is no artwork in the repository (the original's is SSI's).
- **The picture scale.** The game draws a 640 x 360 frame; SDL scales it by whole
  numbers (3x on a 1080p screen, 6x on 4K) with crisp pixels.

## Asking Claude Code on the Mac
In a terminal in the cloned folder, something like:
> Build the tvOS app as docs/APPLE_TV.md describes, with my game files at
> "/path/to/Sword of Aragon". Fix whatever stops it building or running in the
> Apple TV simulator, then commit.
