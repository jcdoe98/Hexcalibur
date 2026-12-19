# Sword of Aragon — reimplementation, draft 11

A portable C99 core for SSI's *Sword of Aragon* (1989), built from the
reverse-engineering notes (SCRIPT_FORMAT.md, GAME_STATE.md, ECONOMY.md and friends).
The core reads **your own original game files** at runtime and contains no game data.

## What works in this draft
- Loads the original files: SWORD.EXE (its DATA statements) and the nine script files
- New game exactly as SWORD.EXE builds it (start date April 871, 6500 GP, all 20 cities)
- The event script interpreter: text, chronicle, menus, switches, skips, restarts,
  variable writes, city selection, WEATHER effects on all your cities
- The full end-of-month sequence: mood, development, seasonal production, taxes,
  food, trade, storage, spoilage, recruits, population, vassal tribute, gold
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
  - title: fanfare, 3.4 s rest, answering phrase (SWORD 5981h), rest, chirp
  - ERRBEEP on dismissed dialogs (PRINTWAIT/PRINTERROR) and before End Month
  - CHIRP on warnings (deaths, attrition, No Movement Remaining), end of a march,
    Sound On, each battle order
  - not done: the computer's melee chirps during enemy turns
- World map views: Classic (the original's map, default), Modern, Overview
  - Overview: hexes at 2x, scrolls both ways, narrower side panel
- Modern Map (needs a "modern" folder in the game folder)
  - layout, roads, rivers, fog from the original's drawing code; only the art changes
  - ground textures per cell, grid lines on land, flat blue water, solid shores
  - tan trails and paths, cobble roads
  - modern city pictures; names are each city's original plate, holder's colour
  - the ruler's army shows a modern figure (one per class)
- Modern battles (in Modern mode)
  - same art on the battle map
  - modern unit figures per picture class, teal recoloured to each side, stack count
  - unit card: men, hits, morale, moves, ammo
  - reachable hexes tinted while moving: yellow in moves, orange by force march (untested)
  - VP shown against the 50 needed to take a city
- Art pack tools
  - tools/modern_pack.py: PNGs (feature_NN, unit_NN, tex_NAME) to the game's PAM files
  - the pack loads only after the original game files have loaded
  - current art is placeholder
- Linux: docs/LINUX.md (untested)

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

## Known questions to check against the original
- **Easy difficulty:** SWORD.EXE multiplies cost factors and people-per-level by
  (difficulty + 3) \ 5 using integer division. Read literally, Easy (1) zeroes them and
  stops all development. Average (2) is the default here until this is checked.
- **Weather and agriculture:** the original applies WEATHER changes to every city you own,
  but leaves out operand kind 0 (Agriculture). This draft includes it
  (`SOA_FIX_WEATHER_AGRIC`, set it to 0 for the original behaviour).
- **The '#' placeholder** in messages is filled with the last amount a script changed.
- **Conscription unrest:** the morale/loyalty hit is multiplied by a variable nothing sets
  (8EB6h), so as compiled conscripting costs no mood. Kept that way; `SOA_CONSCRIPT_UNREST`
  (e.g. 1) turns the formula on.
- **Morale above 100:** nothing in the traced code caps it, so it can run past 100.
- **Attrition divisor:** the original divides by the level in 8BEAh, which holds the
  previous unit's level (the calculator runs after each unit). Kept as compiled.
- **Join's new level** is computed from Reinforce's leftover count (8C68h) in the
  original; the joining unit's men are used here.
- **Variables nothing sets:** several singles are never assigned anywhere (most likely
  misspelt names, which QuickBASIC quietly creates as 0). They're treated as 0:
  - 8BA2h/8EB6h, in character hits and bows;
  - 8BAAh/8EBEh, the favoured-class XP bonus and fixed-type field 17.
- **Army location:** city row 10 holds x * 100 + y (checked against ARAGON.HTZ, where
  Aladda sits at 6,7).
- **Morale lost to hits:** the original uses a stale temporary, which sends morale to the
  floor after almost any hit (a known annoyance at the time). The port uses a tenth of the
  percentage of hits lost; `SOA_LITERAL_MORALE_HIT` restores the original.
- **Template levels:** units 125-159 come out at level 0 because their XP is multiplied by
  a variable nothing sets (8BA2h), whatever their names say ("Cav-10").
- **Year 907 ending:** the original's random ending after year 907 counts from 0 (= 871),
  so it never fires; not ported.
- **Starting moves:** the first month's moves are set at the new game (the army phase
  normally sets them); where the original does this isn't traced.
- **Lost city battles** leave your army on the city's hex; nothing in ARAGON moves it back.
- **Battle map names:** a battle whose map line is empty now gets the terrain's map (it
  used to come out as "$" and fall back to Plain).
- **The SDL build is untested here** (no SDL in the build machine): the platform file was
  checked against SDL2's API by hand and a stand-in header; the shared front end was tested
  headless, including long random-input runs under the address and undefined-behaviour checkers.
