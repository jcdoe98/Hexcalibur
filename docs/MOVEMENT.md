# Sword of Aragon: battle movement and terrain costs (HEXWAR.EXE)

Addresses are image offsets. "Confirmed" = read from the code. "Likely" = inferred.

## The battle map (confirmed)
The map array is at DS:22ECh: MAP(layer, y, x), with layers 0..[22CEh]
(ARAGON sets [22CEh] = 3 before starting a battle).
Each cell is a 16-bit value, split by subroutine C652h:
```
type = cell \ 256        a = cell AND 15        b = (cell \ 16) AND 15
```
a and b are either a size/density value or the two hexsides (1-6) a linear
feature runs through. Roads and rivers use them as hexsides.

**Layer 0, base terrain** (name table at 187Ah, indexed by type+1): 0 Water, 1 Plain, 2 Rough, 3 Hill, 4 Mtn, 5 Top.
For base terrain, a is a roughness/height detail value.

**Layers 1-3, features** (name tables at 1922h-195Fh):
| type | feature | type | feature |
|---|---|---|---|
| 1 | Brush | 11 | Trail |
| 2 | Forest | 12 | Path |
| 3 | Mud | 13 | Road |
| 4 | Sand | 16 | Entrench(ment) |
| 5 | Ice | 17 | Short Wall |
| 6 | Town | 18 | Wall |
| 7 | Fort | 19 | Block |
| 8 | VPts (victory point hex) | 20 | Current |
| 9 | City | 21 / 22 / 23 | Stream / Brook / River |

## Who pays extra (4113h-4210h, confirmed)
Unit field 18 = class*256 + level. Each moving group takes the **worst** penalty
among its units:
| class | penalty | k = 100 + 20*penalty |
|---|---|---|
| 0, 1 (foot infantry) | 0 | 100 |
| 2, 4, 6 and up (bowmen, casters, other) | 1 | 120 |
| 3, 5, 7 (mounted: cavalry, horse bowmen) | 2 | 140 |
Mixing classes in one stack shows "WARNING: Mixed Unit Types."

## Cost to step into a hex (B4B3h-B9BCh, confirmed)
All divisions round to the nearest integer (CINT).
```
base cost = 3 + (a + type)*k/100   for Rough (2), Hill (3), Mtn (4)
          = 4                      for Plain, Top (and Water, which is blocked anyway)
  e.g. foot units with a = 0: Plain 4, Rough 5, Hill 6, Mtn 7; mounted: Rough 6, Hill 7, Mtn 9
for each feature layer in the hex being entered:
  Brush..Ice (1-5)        += (a + 1)*k/200 + type/2       (a = density)
  Trail/Path/Road (11-13)  road level = type - 10, if the road runs out the hexside you enter by
  Town (6)                 counts as road level 1 or more
  Entrench/Sh.Wall/Wall (16-18) on the entry hexside, no road:  += (type - 14)*k/100
  Block (19) on the entry hexside: impassable ("Blocked Hexside.")
  Stream/Brook/River (21-23), unless the move mode is 3 (likely a bridge or ford case):
          += (type - 20)*k/150 if it runs along the entry hexside, else (type - 20)*k/100
then for each feature layer in the hex being left:
  road continues out the same hexside       -> keeps the road bonus
  Entrench/Sh.Wall/Wall on the exit hexside -> += (type - 14)*k/50   (exits cost double)
  Block on the exit hexside                 -> impassable
if travelling along a road (level >= 1):
  cost = base cost - road level + 1         (everything else is ignored)
Water: units can't enter a Water base hex or a hex filled by a River
  ("These Units cannot move into Water!")
```
So a road beats all terrain: Road (level 3) on Plain costs 4 - 3 + 1 = 2, and a Trail
through mountains costs 7 - 1 + 1 = 7 for foot units.
Mounted units pay 40% more for vegetation, walls and rivers.

## Move points and forced marches (3F46h-3FCDh, 5557h-59F3h, confirmed)
- A group's budget is the **smallest** move points left (roster word 3) among its units.
  Shaken units (status bit 2) lose a further quarter of their Move field (likely).
- Each step adds its cost to the group's total. A step is allowed as long as the total
  before the step was under budget, so the last step may overshoot.
  After that: "Maximum Movement Allowed."
- Units can't step into a hex held by the enemy.
- **Force** march (the AI's choice in AI.md, or the player's Force mode): budget x 1.5.
  Afterwards each unit **loses morale = 10 x movement spent / its Move**, with a floor of -50.
- Moving clears the entrenched status bit (word 7, bit 1) (likely).

## Elevation (BC11h, confirmed; see COMBAT.md)
Elevation comes from the base layer via helper 0452h. Combat uses
2 x (attacker elevation - defender elevation), adjusted for walls and rivers on the hexside.

## Not traced yet
- How the AI picks its route (5159h-5AC4h is the movement driver; the step loop is mapped,
  but the choice of next hex isn't)
- Move mode 3's exact meaning for river crossings
- Retreat movement (AF01h, "Serious Error in Retreat!")
