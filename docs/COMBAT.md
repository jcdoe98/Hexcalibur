# Sword of Aragon: the tactical combat system (HEXWAR.EXE)

Addresses are image offsets (file offset = image + 200h). HEXWAR's data segment
starts at file offset 3E30h. "Confirmed" = read from the code; "Likely" = inferred.

## How a battle starts (confirmed)
The programs share variables through a QuickBASIC COMMON block. It sits at about
DS:2000h-2A40h in all three EXEs (same addresses in SWORD, ARAGON and HEXWAR).
ARAGON's battle scripts (opcodes 20-26) fill in the battle roster:
- roster array at DS:2306h, row stride [2310h]; ARAGON's opcode 22 appends rows
- army names at DS:2A14h (4 sides x 4 bytes); [2A0Ah] = side being filled
- [8848h]/[884Ah] are set from opcode 20's operands. HEXWAR uses [8848h] as a
  missile visibility limit (likely weather visibility)
Then ARAGON (8150h-81B8h) stores the terrain under the party, the party
position and a copy of the treasury (DS:2A30h). It sets [22CEh]=3 and RUNs "HEXWAR".

## Unit type table (confirmed layout)
HEXWAR reads unit stats with a helper function at 0125h:
`UnitStat(field, unit) = TYPES(TypeOf(unit), field)`. TYPES is at DS:259Eh.
TypeOf(unit) = roster word 1 AND FFh. The unit's side (owner) = roster word 1 \ 256.
The table comes from SWORD.EXE DATA lines 10843-10867, where the columns are the
field numbers. Range checks in the missile code confirm fields 14-16.

| field | meaning | e.g. Infantry / Dragon |
|---|---|---|
| 0 | Size (figures per unit) (likely) | 40 / 1 |
| 1 | Hits (likely) | 32 / 400 |
| 2 | Morale modifier (likely) | 0 / -10 |
| 3, 4 | AC vs hand, AC vs missile (likely; HEXWAR shows "Defense Miss:" and "Hand:") | 7,7 / -5,-4 |
| 5 | Move (likely; cavalry 15, dragon 32) | 9 / 32 |
| 6, 7 | supply/regen-type values (unknown) | 1,1 / 50,25 |
| 8, 9, 10 | Hand attack: to-hit, damage, special | 10,20,1 / 250,150,4 |
| 11, 12, 13 | Missile: to-hit (confirmed), damage (confirmed), special | 10,10,0 / 150,150,1 |
| 14, 15, 16 | Missile range short / medium / long (confirmed) | 5,8,11 / 2,5,8 |
| 17 | unknown (5-20 for priests, mages, Aragon, dragon, and 10 for HoBow) | 0 / 20 |
| 18 | class*256 + level (confirmed; class 8/9/10 = Ranger/Priest/Mage spell lists, see SPELLS.md) | &H102 / &HA14 |
| 19 | icon (likely) | &H1011 / &H1C00 |

## Missile fire (5D5Bh-6440h; formulas confirmed, some inputs unknown)
For each firing unit:
```
toHit  = RND*50 + [89F4] + roster(u,5)/20                  ([89F4] unknown, likely a skill/morale bonus)
toHit += field11
toHit -= 15 if distance > short; 50 more if > medium; 150 more if > long
toHit += [8B1C]                                            (unknown modifier)
toHit  = min(toHit, 100)
mod    = CINT(10 * [8B28] / [893E])
mod   += 10 * field13 if distance < 3        (point-blank bonus)
mod   -= 50 if distance > visibility [8848]
hits   = (mod/256 + 0.390625) * field12 * roster(u,2) / field1 * toHit / 256
```
The total is applied to the target hex. A second pass (6340h-6440h) spreads it over
the stacked target units, with a random 60-point roll, the target's armor and a
divisor. Messages follow: " Hits to ", " Dispersed.", " Eliminated!".
After firing, the firer's ammo or fatigue (roster word 3) drops by field5/2 (likely).

## Hand-to-hand combat (9C0Eh-AC82h; formulas confirmed, some inputs named by inference)

### Roster words per unit (DS:2306h, word n at column n)
| word | meaning | source |
|---|---|---|
| 0 | link to next unit in the same hex | confirmed |
| 1 | side*256 + unit type | confirmed |
| 2 | current hits | confirmed (capped damage, compared with field 1) |
| 3 | movement points left (attacking and firing spend it) | likely |
| 4 | lowered by 5 x attack type after attacking (cohesion?) | ? |
| 5 | morale (likely; feeds skill and the retreat test) | likely |
| 6 | must be > 0 to fire missiles (ammo, likely) | likely |
| 7 | status bits: bit 1 = entrenched? bit 2 = shaken/confused? | likely |

`figures(u) = CINT(field0 * hits / field1)` (min 1): a unit's strength scales with damage taken.
**Correction (from the hand-cleaned code, decomp/clean/HEXWAR/melee.bas):** in melee each
unit is weighted by w = CINT(hits² / field1), not by figures, and the averages divide by
the sum of w. Morale is totalled after the blows; a defender's entrenchment adds 50 and
dispersal takes 50 once (not per figure). A defender only loses 2 moves if it was hurt.

### 1. Odds and choosing the attack
`R = (attackers' hits + stacking points) / (defenders' hits + stacking points + 1)`, clamped to 0.01..100 (9ABBh).
Attack types: 1 Hand, 2 Charge, 3 Overrun. A player picks from a menu that only offers
types the unit allows ([89F2]). The AI decides with an aggression value G from
its strategy ([8A9E]):
```
a = (24 - G + RND*12) / (G + 12) * R
if a < 0.5 + RND*0.5  -> call the attack off
elif a < 1 + RND      -> Hand
elif a < 2 + RND      -> Charge (if allowed)
else                  -> Overrun (if allowed)
```

### 2. Totals over every unit in the fight
`bonus(u) = MIN(10*type + 20, 10*(field10 + type))` (field 10 = hand special)
For attackers and defenders separately:
```
armorTerm  += figures * (10*field3 - sideMod)     (field 3 = hand AC; higher AC is easier to hit)
skillTerm  += figures * (morale/10 + field8 + bonus)        (field 8 = hand to-hit)
              - 20*figures if status bit 2
defender only: armorTerm -= 2*figures if status bit 1
attacker damage pool += (2 + R) * field9 * (bonus + 100) * hits / (500 * field1)
defender damage pool += 2 * field9 * (bonus + 100) * hits / ((100*R + 200) * field1)
```
(field 9 = hand damage; sideMod is a per-side value at DS:884Ch.)
Each term is then averaged over its side's units. The defender's armor term also
gets the terrain value `[89F4]` (subroutine BC11h). That starts as
`2 * (attacker elevation - defender elevation)` and is lowered further for hexside
features such as walls and rivers. The same value is added to missile to-hit.
High odds make the attacker hit harder and the defender's counterblow weaker.

### 3. Damage to each unit
```
defending unit:  chance = min(100, attSkill - RND*80 + defArmor + 80)
                 hits   = figures/defUnits * attackerPool * chance / 256   (capped at its hits)
                 move points -= 2
attacking unit:  chance = min(100, defSkill - RND*80 + attArmor + 60)
                 hits   = figures/attUnits * defenderPool * chance / 256
```
Attackers get +80 against the defenders' +60, so attacking is slightly favored.
Each unit's morale x figures is totalled per side; status bit 1 adds 50 and bit 2 subtracts 50.

### 4. Costs and aftermath
- Attacker move points: Hand costs field5/2 + 1. Charge and Overrun cost field5/4
  (as read; it looks backwards, so worth checking in play)
- Attacker roster word 4 drops by 5 x attack type
- Messages: "<n> Hits to <army>" for each side
- If no attacker is left in the hex: "All Attackers Eliminated!"
- Otherwise the defender holds when
  `50/R - RND*100 + defenderMorale + 50 >= attackerMorale`; if not, it retreats (code at AC82h)

### 5. The aftermath (AA1Eh-B038h, confirmed; decomp/clean/HEXWAR/melee.bas)
The attackers are already in the enemy hex, under the defenders.
- Hex empty, or only the attackers left: the hex is taken (no message).
- **Hold** (AB00h): the attackers step back out the way they came, on top of whoever
  was there, and each loses 2 moves. Calling the attack off (the computer's odds test)
  and choosing "None" (or Escape) in the attack menu go the same way.
- **Fall back** (AC82h): the defenders look for a hex, starting from the attack's own
  direction and straying `(0.5 - RND) x try` further each try. The three hexsides
  facing the attacker are barred. A blocked or off-map step tries again; water, a
  block on the far side, or a hex holding the attacker's side steps back and restarts
  from direction 0. They may go into an empty hex or one of their friends'. After 8
  tries they hold instead. Units that were dug in lose it (and dispersal with it); no
  moves are taken from them. The step is priced at the attackers' pace.

## Cover (LineOfFire BC11h, confirmed; decomp/clean/HEXWAR/sight.bas)
A number added to the hit chance (missiles) or to the defenders' armour term (melee):
higher is more exposed. `Cover = 2 x (elevation looked from - elevation of the hex)`,
then for each layer of the hex (C = the melee's strength 1-3):

| Cell type | Missiles | Hand to hand |
|---|---|---|
| 0-2 (growth) | -2(A+T) | -(A+T)C |
| 6 town | -5A - 10 | -2A - 2C |
| 7 fort | -8A - 16 | -5A - 5C |
| 11 trail, away from the facing side | - | -2C - 2 |
| 12 path, away | -10 (counted twice, -4 and -6) | -4C - 4 |
| 21 / 22 / 23 water, away | 80 - 4T (-4, -8) / -10 | 21: -4C - 4; 22, 23: -6C - 6 |
| 16 / 17 / 18 wall on the facing side | -10 / -12 / -16 | -6C-6 / -8C-8 / -10C-10 |

The facing side is the hexside the attacker crossed (melee), or whatever the last step
or threat estimate left (missiles: a stale value). Melee looks from the hex the
attacker stepped in from; ThreatEstimate from elevation 2.

## Height check (C345h, confirmed)
Missile fire and spotting walk the hex line from the target toward the viewer. The sight
line starts half a step above the target's elevation and climbs
`(viewer - target) / (hexes + 1)` a hex; any hex above it (rounded) blocks. The hex next
to the viewer is never looked at.

## Victory level (16FDh-1830h, confirmed)
Four sides; VP per side at DS:889Ch. For side s:
`score = VP[s] - VP[s+1] - VP[s+3] + 0.5*VP[s+2]` (sides mod 4; corrected, see BATTLES.md:
allies are sides of the same parity, so s+2 is your ally)

| score | result |
|---|---|
| >= 250 | *Total* Victory |
| >= 150 | Conclusive Victory |
| >= 75 | Decisive Victory |
| >= 0 | Marginal Victory |
| >= -75 | Marginal Defeat |
| >= -150 | Decisive Defeat |
| >= -250 | Conclusive Defeat |
| below | *Total* Defeat |

## The end of a battle (confirmed)
Quitting, the 24th turn, or a side's defeat ends at BattleOver (11A5h), which sets the next
program to GamePath$ ("Aragon") and CHAINs it from the program drive; a missing disk gives
"Please put PROGRAM disk in" and a retry. Everything travels in the shared COMMON block
(victory points, % effective, war chests, the roster); ARAGON picks it up at
BattleAftermath.

## Everything else HEXWAR has (from its strings; all now traced, see decomp/clean/HEXWAR)
- Commands: Move, Show, List, +Fast, -Slow, Hex, Next, Quit, Volume, AutoMV
- Move modes: Normal, Force (forced march), Supply, Attack, Cast
- Hand attacks: None, Hand, Charge (more than 2 moves left after stepping in), Overrun
  (more than 4). Missile fire uses short/medium/long range and line of fire
- Rules: stacking limit, mixed unit types warning, water blocks movement, entrenching,
  retreat, monsters looting and killing townspeople
- Terrain: Water, Plain, Rough, Hill, Top, Brush, Forest, Sand, Town, Fort, City,
  Trail, Path, Road, Entrench, Short Wall, Wall, Block, Current, Stream, Brook, River.
  Each has Visibility and Elevation
- AI strategy per army: Fanatic, Attack, Moderate, Defense
- Deployment: choose a position, random placement, or delay until next turn
- Spell lists, six spells each (now fully mapped in SPELLS.md):
  1. Grow, Dry, Light, Wither, Mud, Vigor
  2. Rally, Exhaust, Heal, Fear, Bridge, Tower
  3. Vigor, Light, Rally, Exhaust, Bless, Heal
  4. Fear, Prayer, Tower, Quake, Cure, Disintegrate
  5. Light, Slow, Confuse, Fear, Mud, Bridge
  6. Haste, Pyro, Quake, Teleport, Disintegrate, Gate
- End-of-battle table: Player, Number, Hits, Gold, VPts, "% Effective", Blessed

## Runtime float operations (for reading any formula)
QuickBASIC 3 keeps floats in Microsoft Binary Format (MBF) in a single accumulator
(FAC, DS:1Ah). qbdis.py now names these runtime calls and prints MBF constants:
57 FAC=CSNG(bx), 71 n tmp[n]=FAC, 75/77 CINT, 7B/7D copy, 7F/81/85 add,
97/99/9B/9D subtract, 8F/91/95 multiply, 87/89/8B/8D divide, 9F/A1/A5 compare,
AD n = multiply by 2^n.
RT3D_34 is RND (from ARAGON's random-number operand).
Run it as: `qbdis.py HEXWAR.EXE start end 3e30` (the last value is the DS file offset).
