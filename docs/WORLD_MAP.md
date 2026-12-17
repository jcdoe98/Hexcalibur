# Sword of Aragon: the world map (ARAGON.EXE)

Addresses are ARAGON.EXE image offsets. "Confirmed" = read from the code.

## The map (confirmed)
`MAP(layer, y, x)` at DS:22ECh, 24 x 24 hexes, 4 layers of 16-bit integers.
The new game loads ARAGON.HTZ (BLOAD at AB9Ch); a save writes `<name>.HT` with BSAVE
(A2ECh-A307h, length 1200h). Same file format either way: 7-byte BSAVE header
(FD seg off len), 4608 bytes of data, then an EOF byte (1Ah).

On the world map the layer count [22CEh] is 2 (6A14h); battles set it to 3.

| layer | holds |
|---|---|
| 0 | base terrain, split as in HEXWAR: type = v \ 256 (0 Water, 1 Plain, 2 Rough, 3 Hill, 4 Mtn), detail a = v AND 15 |
| 1, 2 | features (same type table as battles: 1 Brush, 2 Forest, 6 Town, 11-13 Trail/Path/Road, 21-23 Stream/Brook/River; 14 and 15 appear too, meaning unknown); a and b = (v \ 16) AND 15 are the hexsides a road or river runs through |
| 3 | the hex's code: \|v\| \ 100 = city 0-19, 20-99 a special site, 100+ open terrain (its battle map is ARAGON DATA line 727-730, entry (code-100) AND 31); \|v\| MOD 100 = the encounter chance in percent |

**Negative = unexplored.** Stepping onto a hex makes every cell within one hex positive in
all four layers (2406h-24E4h). The hex is labelled "Unexplored Hex" while layer 3 is
negative (05D4h).

Hex labels (05C0h-0733h), from layer 3 and the city's status (V10 row 8):
< 100 Player City, 100-199 Vassal City, 200-299 Ally City, 300-309 Defeated City,
310-329 Under Siege, 330+ Oppon City; anything not a city is "Undeveloped Hex".

Geometry and directions are the same as in battles: odd columns sit half a hex higher;
1 N, 2 NE, 3 SE, 4 S, 5 SW, 6 NW.

The current hex (cursor) is 22D0h/22D2h, saved in the .HS as 7A3Ch/7A3Eh (`party[2]`,
`party[3]`; the new game puts it on Aladda, 6,7). 7A38h/7A3Ah are the screen's scroll
position. Script operand kind 9 reads layer 3 at the current hex, and writing kind 9 sets
it (922Dh), so scripts can clear or change an encounter.

## Units on the map (confirmed)
`HEX(y, x)` at 22FAh holds the first unit on each hex; roster word 0 links to the next.
All your units on one hex form one list. Moving units onto a hex that already holds
units joins the lists (2578h-25B7h). The port keeps one army per hex and merges on arrival.

## Moving (228Fh-27BDh, confirmed)
1. Pick units on the current hex ("Units to Move>"). The group's moves are the lowest
   moves left (roster word 3) among them. At 0: "No Movement Remaining."
2. Press a direction. The cost (2A17h) is set by the hex you **leave**, weather in 7A44h:
   - base = type + detail + 7A44h + 1 for Rough, Hill and Mtn; otherwise 7A44h + 2
   - each feature on layers 1-2 with type < 6 (brush, forest, mud, sand, ice): + detail + 1
   - rivers 21-23: + (type - 20) if the river runs through the side you leave by,
     otherwise + (type - 18)
   - a town or fort, or a trail/path/road through the exit side: the cost is base - 1 instead
   - feature 19 (Block) on the exit side: "Movement Blocked."
3. Then the hex you **enter** (2C33h):
   - Rough, Hill or Mtn with detail >= 7A48h: "Impassable Terrain."
   - Block on the entry side: "Blocked Hexside."
   - water (layer 0 < 256), or layer 2 at or over 7A4Ah * 256 + 5120 (a river of type
     20 + 7A4Ah or more), with no town, fort or road through the entry side: "Impassable Water."
4. The step happens. Every unit in the group pays the cost (moves can't go below 0, so the
   last step may cost more than is left), loses its camp state, and gets the new X, Y.
5. March attrition (25F4h, 27CBh): r = CINT((0.25 + RND) * 7A46h). If r > 0, each unit
   loses CINT(men * r / (50 + level * RND * 10 + men * RND)) men, plus one more if
   r > RND * 100; the ruler never loses any. "Name has died." for heroes, then
   "Attrition: N men."
6. What's there (76F8h, 26F4h-276Ch):
   - open country or a site (code > 19): if chance > RND * 100, or the chance is 0, run
     the **RANDOM** script (code >= 100) or **SPECIAL** (sites 20-99)
   - a city whose status is 100 or more: run the **BATTLE** script
7. Repeat from 1 until the moves run out or a script ends the move (8A00h).

Weather defaults each month (5A65h): 7A44h = 0, 7A46h = 0, 7A48h = 2, 7A4Ah = 2, so by
default Mtn/Hill/Rough of detail 2+ and brooks and rivers without a bridge or road are
impassable, and there's no march attrition. The WEATHER script changes them through
operand kinds 16-19.

## Camp (2044h-21AAh, confirmed)
"Units to Camp>": every picked unit needs at least half its full movement left
(INT(TYPES move * 0.5)), or "Not Enough Movement Remaining." Then the picked units get
roster word 7 = 1 and no moves left. Next month's
army phase gives them half moves and half attrition.

## Script op 27 (7C37h, confirmed)
Direction = CINT(A + B), clamped to 0-6. 0 ends the move. Otherwise the moving group is
pushed one hex that way for free, joins what's there, and the move ends. None of the
shipped scripts use it.

## After a battle
Nothing moves the army back after a lost city battle: it stays on the hex.

## Not traced yet
- Feature types 14 and 15 on the world map (they don't change movement)
- Modes 2 and 3 of the move routine (8BCAh; they skip some checks and aren't used by Move)
- Enemy armies: none are kept on the world map. Enemies exist only inside battles set up
  by the BATTLE, EVENT and INVASION scripts.
- The .HI file written with each save (A33Dh-A37Eh)
