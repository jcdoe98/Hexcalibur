# Sword of Aragon: the picture files (*.BIN)

All five files are BASIC `BSAVE` dumps: a 7-byte header (`FD`, segment, offset, length),
the data, then an EOF byte (1Ah). The game `BLOAD`s each into an integer array and hands the
array to the WINDOW library's drawing routine, `ICON` (WINDOW.EXE, routine table at load
segment 10F7h; `ICON` is at 0666:0F6Dh, image offset 75CDh). Everything below is read from
that code. `tools/bin2png.py` turns the files into PNGs.

## One picture
Every picture, in every file, is the same little sprite:

| bytes | meaning |
|---|---|
| 0-1 | x offset in pixels (signed), added to where it's drawn |
| 2-3 | y offset (signed) |
| 4-5 | width in bytes (8 pixels each) |
| 6-7 | height in rows |
| then | rows top to bottom; each row is width pairs of bytes |

So it's 2 bits per pixel, kept as two 1-bit masks side by side for each 8-pixel column:
byte 0 of a pair is mask **A**, byte 1 is mask **B** (most significant bit = leftmost pixel).
The drawer (0666:0D8Eh EGA, 0666:0F12h CGA) does, per pixel:

    screen = (screen AND NOT (A OR B)) OR (B AND colour_B) XOR (A AND colour_A)

| A | B | pixel |
|---|---|---|
| 0 | 0 | transparent: the screen shows through |
| 1 | 0 | colour A |
| 0 | 1 | colour B |
| 1 | 1 | colour A XOR colour B |

The pictures don't carry colours of their own: each one has two, picked per video card.
That's how one 2-bit sprite gives three colours plus transparency, and why the same unit can
be drawn in each side's colours.

Colour bytes: in EGA (mode 0Dh, 320 x 200, 16 colours, default palette; the library never
changes the palette) the low nibble is the colour, and the high nibble normally repeats it
(for the Tandy mode, which packs two pixels to a byte). On CGA (mode 4, palette 1: black,
cyan, magenta, white) the byte is a pattern for 4 pixels, 2 bits each, so a colour can be
a dither: AAh is solid magenta, 55h solid cyan, FFh white, 44h cyan on every other pixel.

The video modes, as the library numbers them: 10h Hercules, 21h CGA, 31h Tandy (BIOS mode 9),
41h EGA (BIOS mode 0Dh). Pixels on those 320 x 200 screens were 1.2 times taller than wide.

## CITY.BIN, FEATURE.BIN, LOGO.BIN, MAGIC.BIN
A directory of 8-byte entries, the first being a header:

| entry | bytes |
|---|---|
| 0 | number of pictures, then 6 zero bytes |
| 1..n | picture offset (from the start of the data), Hercules colours A B, CGA colours A B, EGA/Tandy colours A B |

The drawer picks the colour pair at entry+2, +2 more for odd modes (CGA, Tandy, EGA), +2 more
for modes 30h and up, so Hercules uses bytes 2-3, CGA 4-5 and EGA and Tandy 6-7.

| file | pictures | what |
|---|---|---|
| CITY | 13 | the big city drawings on the city screen |
| FEATURE | 44 | map icons: the 20 cities with their name plates, mountains, trees, towns, coast and river pieces |
| LOGO | 5 | SSI logo, a bar, "presents", the title, the sword emblem |
| MAGIC | 10 | the magic items (sword, lance, bow, shield, wand, amulet, sceptre, crown) and two crowd scenes |

## UNIT.BIN: pictures built from layers
The drawer is called with a word whose high byte is a picture number and low byte a set of
flags. High byte 0 means "picture number = low byte" in one of the files above. Otherwise
it builds a unit from UNIT.BIN:

| offset | meaning |
|---|---|
| 0 | number of unit pictures (28) |
| 2 | offset of the colour table (146h) |
| 8 x p | for picture p: body layer, second layer, shield table, weapon table (4 words) |

The colour table has three 32-byte sections: Hercules (+0), CGA (+20h), EGA/Tandy (+40h).
Each section holds 4 **colour schemes** of 8 bytes, one A/B pair for each of the 4 layers.
The caller passes the scheme; the unit window uses 3, scripts pass their own.

Drawing picture p with flags f and scheme s:
1. the body (word 0) in the scheme's first pair
2. the second layer (word 1) in the second pair
3. if bits 4-6 of f are k = 1..3: entry k of the shield table (word 2) in the third pair
4. if bits 0-3 of f are m = 1..9: entry m of the weapon table (word 3) in the fourth pair

All layers share the same origin. The shield tables hold 3 pictures each, the weapon tables
9 or 5.

The word is field 19 of the unit's TYPES row, built by the design calculator (SWORD 43BCh,
`soa_design_unit` in the port): high byte = class (1-5 units, 6-10 characters; the ruler
gets class + 5, so 11-15 are the rulers carrying a banner; 16-28 are the fixed and monster
types), bits 4-6 = shield, bits 0-3 = weapon (8 or 9 = bow, 6-8 polearms for foot), bit 7 =
mounted or barded (not used for drawing).

The four EGA schemes make the sides' colours: scheme 0 red, 1 green and blue, 2 magenta,
3 cyan with yellow shields and white weapons.

## In the port
`src/pics.c` loads the five files from your game folder and draws a picture into an RGBA
canvas (`soa_pics_*` in `include/soa.h`); nothing is drawn if the files aren't there. The
front end uses them for:
- the title, laid out from SWORD's DATA line 23368 (picture, x, y), at twice the size;
- the scripts' scenes (opcode 6 names the file, 7 draws one of its pictures, 8 a unit
  picture in a colour scheme), shown at the top of the next dialog, e.g. the orc band
  of the opening invasion and the magic items in AFTER;
- each city's FEATURE picture on the world map (picture city + 1), coloured by who
  holds it as ARAGON does at 0464h: yours cyan (3), vassal light blue (9), ally green
  (2), enemy red (4), colour B black;
- the leader's unit picture for each of your armies (scheme 3), and the top unit of
  every battle stack in its side's scheme.
Not used yet: FEATURE's terrain pieces (mountains, trees, towns, coast), which the
WINDOW library places from the map cells by a rule not traced, and CITY.BIN's big city
drawings (the scripts draw them when they load "city").

## The world map, as the library draws it
WINDOW.EXE turns out to be compiled QuickBASIC too, so `tools/qbdis.py`/`qbdec.py` read
it (see `decomp/clean/WINDOW/drawhex.bas`). The map window is 10 x 6 cells of 32 x 32
pixels, odd columns 16 higher. Each cell gets a ground fill, then FEATURE pictures at
fixed spots that depend on the cell's grade: rough 21, hills 23-24, mountains 25-26,
brush 27-28, forest 29 (crown) + 30 (trunk), town houses 31-32, bank pieces 33-44, and
the city's own picture. Ground colours, roads, rivers and walls come from QUADRIL's pattern fills
(`decomp/clean/WINDOW/quadril.bas`). `src/render.c` draws all of it exactly, and the
port's "Classic Map" (in the GAME menu and the battle menu) shows it at twice the size:
brown land, blue water flecked with cyan, red dithered roads, the towns' houses.
