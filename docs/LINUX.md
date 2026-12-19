# Building on Linux

**Untested.** Hexcalibur is in beta and has not been built on Linux yet. It builds without
warnings on macOS with the same Makefile and strict flags, and the code is plain C99 + SDL2.

    sudo apt install build-essential libsdl2-dev     # Debian/Ubuntu; other distros: gcc, make, SDL2 dev package
    make            # core library, soa_cli, soa_headless (no SDL needed)
    make soa        # the playable version (SDL2)
    ./soa "/path/to/your/Sword of Aragon"

- You need your own copy of the game: the folder with SWORD.EXE, ARAGON.EXE, HEXWAR.EXE,
  the .BIN pictures, the script files and TERRAIN (the GOG install has them).
- Keys: arrows move, Enter is OK, Escape is Back, Tab (or M) is the menu.
- Modern map: put a `modern` folder (tools/modern_pack.py) in the game folder.
