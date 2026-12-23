# Hexcalibur — reimplementation, draft 11

Hexcalibur is a portable C99 core for SSI's *Sword of Aragon* (1989), built from the
reverse-engineering notes (SCRIPT_FORMAT.md, GAME_STATE.md, ECONOMY.md, ktl).
The core reads **your own original game files** at runtime and contains no game data.

## What works in this draft
- The entire game should be playable.  The game has been tested on macOS and tvOS, theoretically it should build on Linux and iOS.  Windows and Android to come.
- Coming soon:
    - Better button mapping
    - PSone style “modern map,” complete with all new (optional) artwork
    - “Modern map” option for battles
    - A proper tutorial mode and in-game help menu

- **New in draft 11: the unit menu on screen.** "Army" on a hex opens the army screen:
  every unit with class, men, level and moves, and the chosen one's hits, upkeep and gear.
  With your ruler there you get the original's orders: Make (class, how many recruits, a
  name, then Equip), Hire a character (prices shown per class), Equip slot by slot (only
  what the class and level allow, Back steps to the slot before), Train, Reinforce,
  Decommission (refund shown), Join (to another unit of the same class) and Name. Every
  order shows its price before you agree. Other armies can be looked at and renamed.
- **New in draft 10: battles on screen.** When a battle starts you choose to lead the army
  or leave it to your commanders. Leading it opens the battle map: terrain, height, walls,
  rivers and roads, every unit as a coloured token with a health bar (gold dot = hero),
  and fog beyond your sight range. OK on your units picks them (the whole stack or one) and
  gives their orders: Move and Force March (the route is planned for you and shown in
  yellow as far as the moves reach), Attack (Hand to Hand, Charge or Overrun into the next
  hex), Fire, Cast Spell (pick the spell, then the hex), Entrench, Supply (with the price)
  and Place on turn 1. MENU gives End Turn, Next Unit, Auto Move (the four boldness
  settings), Status, the Battle Log and Quit. What happens in each order and each enemy turn
  is shown as it happens.
- **New in draft 9: a graphical front end** (`frontend/`). Title screen, new game (name,
  class, both difficulties, standard units), the world map drawn hex by hex with terrain,
  forests, rivers, roads, cities coloured by who holds them, fog of war and your armies;
  pick a hex and march with the cheapest route shown; the City screen with Develop,
  Conscript and Tax; army lists; script text and choices in dialogs; month-end news; and
  saving (it saves at every month end, and Continue picks up from there). Everything
  works with seven buttons (arrows, OK, Back, Menu), so it fits a keyboard, a controller
  or the Siri Remote.
- **New in draft 8: the City menu.** Develop (once per sector a month, the original's
  costs and refusals), Conscript (the batch price that climbs past pop/20, half the city at
  most, into the Recruit pool) and Tax (0-80%), traced from ARAGON (see ECONOMY.md)
- .HS save files in the original format (load and save; round trip is byte-identical)
- **New in draft 2: armies.** The equipment table and the 25 fixed unit types from
  SWORD.EXE; both difficulty settings (economic and opponent); the ruler's class; the
  standard units for each class (heroes with their kits, the three or four starting
  units, their purchase price taken off the 6500 GP)
- **The army phase of the month:** upkeep into expenses, training, movement reset and
  winter attrition (men lost, heroes dying, empty units removed)
- .HR army files in the original record layout (round trip is byte-identical)
- **New in draft 3: the unit menu.** Make, Equip, Train, Reinforce, Decommission, Join,
  Hire (and the free "attracted a Character" hire) and Name, with the original's rules,
  prices, refunds and refusal messages. Each order can be priced first without changing anything.
- **New in draft 4: battles.** Script opcodes 20-29 set battles up from the BATTLE,
  EVENT and INVASION files; the .HTZ battle maps load from TERRAIN; cities get walls and
  buildings by their Structure and Fortification. The battle runs on the 24x24 hex map
  with deployment, recovery and leadership, movement costs, missile fire, hand to hand
  (Hand, Charge, Overrun), retreats, the computer's tactics and victory points. Afterwards
  your units take the original's losses and gain experience, and the AFTER script runs
- **New in draft 6: battle controls.** A front end can now play your side: move (normal or
  forced), fire, attack (Hand, Charge, Overrun), cast, entrench, supply, place units at
  deployment, hand the turn to AutoMV, end the turn or quit/retreat; plus queries for the
  map, units and move costs (see BATTLES.md). Bridge, Tower and Teleport are in. The CLI's
  `-p` lets you play battles by typing orders
- **New in draft 7: the world map.** Armies march across the 24x24 map with the original's
  terrain and river costs, roads, impassable mountains and water (all set by the weather),
  march attrition, fog of war (hexes are revealed as you go), joining and splitting armies,
  and camping. Arriving runs the RANDOM, SPECIAL or BATTLE script just as ARAGON does, so
  encounters and city assaults happen on the map. The map saves as an `.HT` file in the
  original format (see WORLD_MAP.md). Script op 27 and operand kind 9 (read and write) are in
- **New in draft 5: spells.** Rangers, Priests and Mages cast in battle with the original's
  power, range, costs and effects, and the computer picks spells with the original's
  priority lists (Light, Bless, Prayer, Rally, Vigor, Heal, Cure, Fear, Confuse, Exhaust,
  Slow, Haste, Pyro, Disintegrate, Quake, Mud/Dry/Grow/Wither, Gate)
- Unit types 125-159 (the battle templates such as "Spear-3") and the world map
  (ARAGON.HTZ) for script operand kind 9
- **The whole unit design calculator:** hits, combat fields, missile ranges, stacking,
  movement and ability bits for every class and piece of equipment

## Since draft 11 (bullets for the author to write up)
- App name on the Apple TV: Hexcalibur (bundle id unchanged)
- Apple TV build: Xcode-only script, tools/build_tvos_ipa_xcode.sh GAME_DIR [OUT.ipa]
- Apple TV sound: audio session set up; the original's sounds restored
- Apple TV input: a held d-pad direction repeats (after 0.3 s, then 10 a second) until released; repeats only
  while the game waits for input
- Apple TV icon and top shelf: platform/apple/tvos-Assets.xcassets (icon: OSR take A, art repo icon/osr_t1.png;
  top shelf: icon/banner_t2.png), compiled by actool in tools/build_tvos_ipa_xcode.sh
  - title: fanfare, 3.4 s rest, answering phrase (SWORD 5981h), rest, chirp
  - ERRBEEP on dismissed dialogs (PRINTWAIT/PRINTERROR) and before End Month
  - CHIRP on warnings (deaths, attrition, No Movement Remaining), end of a march,
    Sound On, each battle order
  - not done: the computer's melee chirps during enemy turns
- Removed: the port's own overview maps (world and battle) and every drawn stand-in
  (hex fills, drawn cities, armies, units, the drawn title sword)
- The game now needs the original picture files too (FEATURE.BIN, UNIT.BIN...);
  without them it stops with a message, as for SWORD.EXE
- Modern mode removed (modern map, modern battles, tools/modern_pack.py); the original's view only
- Modern Map restarted (game menu: Modern Map / Classic Map; classic is the default)
  - ground textures from GAME/modern (tex_plain, tex_grass for forest, tex_earth for rough and hills, tex_top for
    mountain tops, with icy spikes and falling snow, tex_mud, tex_sand); mountains bare rock; thin cell outlines
  - tex_plain = art repo desc33/tex_grass_t9_warm2.png (grass with dirt patches); tex_grass = desc33/tex_plain_t2_boost.png
    (dense grassland), swapped 2026-12-22
  - fog: grey swirls that turn slowly, a soft cloud-like edge over explored ground; crinkly edges between ground types
  - sea: modern blues shaded by depth, foam along the coast, ripples that move (a 0.1 s tick on the world map, Mac and TV)
  - roads and rivers: the original's shapes, bent into long smooth curves (straight again near cities, so they
    arrive), with dark edges and detail (cobbled paths and
    roads, specked trails); walls stone bricks, entrenchments earth, both outlined
  - mud: small drawn puddles on the original's mud spots, over the mud texture; sand: the texture only
  - art from GAME/modern (tools/modern_pack.py): rough, hills, mountains, brush, trees, houses; trees drawn on top;
    every picture shrunk to the original's own size and place (its visible part, bottom-centred)
  - the army leader shows its class's modern figure, shrunk to fit its cell
  - cities: your art, the original's name plate, outlined blue if yours, red if opponent or under siege
  - effects (game menu: Effects: Light / Full): Light = clouds, motes, soft light shafts, light tilt-shift
    (0.45) and vignette (0.15); Full adds haze, bloom, full tilt-shift and stronger vignette (0.38)
  - rough and hill ground: tex_earth = art repo desc33/tex_earth2_t4.png (reddish arid dirt; hills 22% darker)
  - mud cells: tex_mud only (the drawn mud spots removed)
  - brush (features 27, 28): art take D (desc33/feature_27_t23, feature_28_t23; base strip cut at row 11, a black
    top outline where the top was cut off), drawn at its exact art size (never enlarged by a fraction: that doubled
    outline columns), bottom-centred in the 1.5x box
  - small hills (features 21, 22): two low hills each, take B (desc33/feature_21_t21, feature_22_t21; base strip cut
    at row 11, art repo cut_base.py); 22 is drawn now too
  - hills and mountains (features 23-26): green pixels recoloured to the picture's own red
    (art repo degreen_hills.py; originals in desc33/picks/before_degreen)
  - clouds gather over mountains and mountain tops, and heavily over open ocean (water 24+ px from land)
  - battles in Modern mode: the same look on the battle map; one modern figure per stack in its side's colour
    (the original's red / green / magenta / cyan), outlined blue for friends, red for foes
- Text layer: text is drawn at 3x (1920 x 1080) on its own layer over the 640 x 360 frame, scaled smoothly,
  so it is not blocky; the frame keeps sharp pixels (fe.h present_text; SDL, tvOS, headless shots at 1080p)
- Fonts: Cinzel (SIL OFL, baked by tools/bake_ui_fonts.py into frontend/font_ui.h at 1x and 3x) for all text; tables keep
  their columns (cells placed on the old 8 px grid, numbers right-aligned); Cinzel has no lowercase (small caps)
- Tutorial (title menu): Mission 1, running a city (frontend/tutorial.c): a fresh unsaved game (warrior "Heir",
  easy/easy, standard units); a lesson box the first time each screen is reached; goal on the bottom bar:
  Conscript in Aladda, Make a unit, Camp; then MISSION COMPLETE and back to the title. Text:
  docs/tutorial/mission1_city_DRAFT.md
- Tutorial Mission 2, a field battle: the standard army against Goblins (3 Spear-0, 2 Jav-0, box at 10,10; yours at 3,10) on HILLBRSH; lessons for
  the battle map, placement, orders, fire, attack, the battle menu and turns; steps: move, fire, hand attack, end turn,
  then win (Marginal Victory or better); the Lead/Commanders choice is skipped
- Linux: docs/LINUX.md (untested)
- decomp/ moved to a separate private repo (jcdoe98/Hexcalibur-decomp), removed from this
  repo's history; decomp/... paths in docs and comments refer to it

## Not in yet
- Monster looting in city battles (see BATTLES.md)
- A few script variable kinds (32 and up) read as 0

## Build and run (desktop)
    make                      # or: cmake -B build && cmake --build build
    ./soa_cli /path/to/game -m 12 -c 0       # a year of a new game, then Aladda's screens
    ./soa_cli /path/to/game -m 24 -a -v      # auto-develop each month, show debug notes
    ./soa_cli /path/to/game -w save.HS       # write a save
    ./soa_cli /path/to/game -k 7 -A          # a Knight's starting army, with upkeep
    ./soa_cli /path/to/game -m 6 -F 20 -A    # test: army in open country in harsh weather
    ./soa_cli /path/to/game -A -b "HILLFRST 125 2 128 2 103 3"   # test battle on a map
    ./soa_cli /path/to/game -P 1,4 -S BATTLE                    # the scripted attack on a city
    ./soa_cli /path/to/game -p -b "PLAIN 125 2 111 1"            # fight it yourself (type "map")
    ./soa_cli /path/to/game -G -M "1 1 h 2 3 e 3 3 m"         # march on the world map
    ./soa_cli /path/to/game -c 0 -C "quote 0; con 0; tax 0 20; dev 0 0"   # City menu
    ./soa_cli /path/to/game -A -x "train 40; hire 7 Bob; decom 42 10; items 41"
                              # unit orders (see the comment at the top of cli/soa_cli.c)
Options: -m months, -s seed, -n name, -d economic difficulty (1-3), -o opponent difficulty,
-k ruler class (6 Warrior, 7 Knight, 8 Ranger, 9 Priest, 10 Mage), -u no standard units,
-C City menu orders (tax C R; dev C SECTOR; con C [N]; quote C), -G world map, -M world orders (1-6 step, c camp, h hex, s TYPE,TYPE split, m map, e end month),
-l / -w load / write .HS (and .HT, the map, next to it), -r / -W load / write .HR, -c city to show at the end
(-1 for none), -A army screen, -x unit orders, -a auto-develop, -i choose menu options yourself, -v debug.
The game folder is the one holding SWORD.EXE and the script files (the GOG install's
game folder works as-is; file names are matched in any case).

## The graphical game
    make soa                       # needs SDL2 (brew install sdl2, or apt install libsdl2-dev)
    ./soa /path/to/game            # or put the game files in a "game" folder next to it
    cmake -B build -DSOA_BUILD_SDL=ON && cmake --build build   # same with CMake

Keys: arrows move the cursor; Enter or Space = OK; Esc or Backspace = Back; Tab or M = Menu.
Controllers: d-pad, A = OK, B = Back, Start or Y = Menu.
On the map, OK on a hex gives its orders (Move, Camp, Army, City, End Month). Move shows
the cheapest route to the cursor (yellow while your moves last); OK marches.
Saves go to SDL's per-user folder as SAVEGAME.HS/.HR/.HT (the original formats).

The screens are drawn in software at 640 x 360, which scales to 1080p by exactly 3; the
platform layer only shows the frame and reports buttons (`frontend/fe.h`).
`make soa_headless` builds a window-less version for tests: it takes keys as a string and
writes screenshots (see the top of `frontend/plat_headless.c`).

The font is rendered from DejaVu Sans Mono (`frontend/FONT_LICENSE.txt`).

## Apple TV (tvOS) plan
The core has no platform code, so it builds unchanged for tvOS:

    cmake -B build-tvos -G Xcode -DCMAKE_SYSTEM_NAME=tvOS -DSOA_BUILD_CLI=OFF

Then add `libsoa` to a tvOS app target. The SDL2 front end in `frontend/` is option 1 below:
build SDL2 for tvOS (its Xcode project has a tvOS target), add `frontend/fe.c`,
`frontend/gfx.c` and `frontend/plat_sdl2.c` plus the core to an Xcode tvOS app target, and add
your game folder to the app's resources as `game`. The Siri Remote arrives as a controller;
check on the device that its Menu button comes through as Back (the code also turns off
SDL's "Menu leaves the app" behaviour).

Two front-end options:
1. **SDL2**, which supports tvOS. The same front end then runs on macOS, Linux,
   Windows and handhelds.
2. **A native Swift shell** (SwiftUI or SpriteKit + Game Controller framework) that calls
   the C API through a bridging header. This is the more natural fit for the Siri Remote and tvOS focus.

Either way the front end supplies the `soa_io` callbacks (text, menus, pictures, reports).
The game was designed for the keyboard, so menus map well to a remote or controller.
Game files: tvOS apps can't browse the file system, so bundle a folder the user copies in
(for example through the Files app on a Mac during development), or fetch them on first launch.

## Layout
    include/soa.h      public API and game state (original addresses in comments)
    src/exedata.c      QuickBASIC DATA statements from the EXE (RESTORE / READ)
    src/text.c         message text decoding and control-line parsing
    src/script.c       script interpreter (ARAGON 7955h)
    src/month.c        end-of-month sequence and city economy (ARAGON 5574h-5BF0h)
    src/state.c        new game (SWORD 10FBh) and .HS saves
    src/army.c         unit tables, design calculator, starting party, army phase, .HR files
    src/units.c        the unit menu: make, equip, train, reinforce, decommission, join, hire
    src/battle.c       tactical battles, battle script opcodes and the aftermath
    src/world.c        the world map: moving, costs, encounters, camp, .HT files
    src/data.c         file loading and helpers
    cli/soa_cli.c      text-mode test driver
    frontend/fe.c      the graphical front end: screens, map drawing, dialogs
    frontend/battle_ui.c      the battle screen
    frontend/units_ui.c       the army screen and unit menu
    frontend/gfx.c     software drawing (rectangles, lines, hexes, the bitmap font)
    frontend/plat_sdl2.c      window, keys and controllers with SDL2 (desktop and tvOS)
    frontend/plat_headless.c  no window: scripted keys and screenshots, for tests

## Open questions from the decompilation
- **Easy difficulty:** SWORD.EXE appears to have a math problem with the easy difficulty, which accidentally sets certain enemies to difficulty 0.  They are manually set to 2 for now.
- **Weather and agriculture:** SWORD.EXE did not apply weather effects to agriculture areas.  This has been fixed; set `SOA_FIX_WEATHER_AGRIC to 0 for the original behavior.
- **Morale above 100:** nothing in the traced code caps it, so it can run past 100.
- **Variables nothing sets:** several variables are never assigned.  QuickBASIC treats these as 0.  Sometimes I fixed these (like the weather bug), sometimes I left them (like if the fix would screw up balance).
  - **Conscription unrest:** the morale/loyalty hit is multiplied by an undeclared variable, so originally conscripting cost no mood. Kept that way; `SOA_CONSCRIPT_UNREST` (e.g. 1) turns the formula on.
- **Battle map names:** a battle whose map line is empty now gets the terrain's map.
- **The SDL build is untested here** The code has only been tested against SDL2.
