# Sword of Aragon: spells in battle (HEXWAR.EXE)

Addresses are image offsets. "Confirmed" = formula read from the code.
"Likely" = the handler's shape was read, but not every step was traced.

## Who can cast (6A5Ah-6B69h, confirmed)
Unit field 18 = class*256 + level. Class 8 uses the Ranger lists, class 9 Priest,
class 10 Mage. Any other class cannot cast.
```
power P   = min(level, 12)
          + (min(level, 36) - 12) / 2     if level > 12
          + (level - 36) / 3              if level > 36
long range  = 3P + 6     short = long/3     medium = 2*short
spells known N = min(level, 2 * spell points)   (spell points = roster word 6)
```
The list shown is the first N spells of the class's 12 (6 from list A, then 6 from list B).
So higher-level casters know more spells and draw on a bigger pool.

**Cost of casting spell #n (72C8h, confirmed):** spell points drop by n/2, so later
spells cost more. Move points drop by 2/3 of the caster's Move. Status bit 4 is cleared.
A spell that can't find a valid target prints "<spell> spell failure." and costs nothing.
There is no random failure roll.

The AI picks spells with a priority chain (6F50h-7124h), using coin flips (RND < 0.5)
and conditions such as whether enemies are adjacent.

## Spell lists (ON-GOTO tables at 7247h / 7274h / 72A1h, confirmed)
| # | Ranger (8) | Priest (9) | Mage (10) |
|---|---|---|---|
| 1 | Grow | Vigor | Light |
| 2 | Dry | Light | Slow |
| 3 | Light | Rally | Confuse |
| 4 | Wither | Exhaust | Fear |
| 5 | Mud | Bless | Mud |
| 6 | Vigor | Heal | Bridge |
| 7 | Rally | Fear | Haste |
| 8 | Exhaust | Prayer | Pyro |
| 9 | Heal | Tower | Quake |
| 10 | Fear | Quake | Teleport |
| 11 | Bridge | Cure | Disintegrate |
| 12 | Tower | Disintegrate | Gate |
A spell shared by several classes runs the same code, though some scale differently by class.

## Effects
RND is a random number from 0 to 1. P is the caster's power.

### Support
| Spell | Effect | Status |
|---|---|---|
| Light | battle visibility = P + 8 hexes (affects missile fire past visibility) | confirmed |
| Bless | your side's protection += min(100, 2P*RND + 10), total capped at 100. This is the per-side value that makes your units harder to hit in melee and missile combat | confirmed |
| Prayer | same formula, stored in a second protection slot, so it stacks with Bless | confirmed |
| Rally | every unit in the target hex gains morale: Ranger min(100, 2P*RND + 10), Priest min(100, 5P*RND + 15); morale caps at 150. Units that reach 75 lose the shaken/entrenched status bits | confirmed |
| Vigor | every unit in the hex gains vigor (roster word 4, the value attacks use up): Ranger min(100, 3P*RND + 10), Priest min(100, 5P*RND + 20); vigor caps at 100 | confirmed |
| Haste | chosen units; weight = sum of hits²/full; V = Ranger min(75, 16 + 16P/weight), Mage min(100, 20 + 20P/weight). Moves x (100+V)%, stamina - (2RND+RND)V/3; stamina below 0 becomes hits lost (half) | confirmed |
| Heal | one unit regains Ranger (RND+1)*P + 2 or Priest (RND+2)*P + 4 hits, up to its maximum | confirmed |
| Cure | every unit in the caster's hex recovers min(100, P*(0.75 + 0.75*RND))% of its full hits, a fresh roll each | confirmed |

### Attack and hindrance
| Spell | Effect | Status |
|---|---|---|
| Fear | morale of every unit in the hex drops by Ranger 4P*RND+20, Priest 3P*RND+20, Mage 5P*RND+15 (-10 past medium, -5 past short range). Units falling below 25 are dispersed (status bit 2) | confirmed |
| Confuse | C = 5P+35 (-10/-5 by range); a unit is confused when RND*C > its morale **and it is already dispersed** (as compiled; = 0 was surely meant), which clears its entrenchment | confirmed |
| Exhaust | every unit in the hex loses 2P*RND + 20 stamina (-10/-5 by range) | confirmed |
| Slow | units in the hex lose min(80, 4P*RND + 25)% (Ranger code: 3P*RND + 15) of their moves, -10/-5 by range; fails on a friendly hex | confirmed |
| Pyro | fireball: target must be within long range. Radius = P/6 hexes. Each enemy unit in the area takes (0.25 + 0.25*RND)*P hits; friendly units are spared | confirmed |
| Disintegrate | short range only. Strength D = 2P*RND + 10. Walls and blocks in the target hex up to height D/20 are destroyed. If the hex is a city, its Structure and Fortification levels can each drop by 1 (chance 4D% and 3D%). **Every** unit in the hex takes D hits, friend or foe | confirmed |
| Quake | short range, one hex. Q = Priest 0.25P*RND + 1, Mage P/5*RND + 1. Buildings, forts and gates lose Q levels, walls Q grades (gone if less); the city may lose Structure (25Q%, not below 1) and Fortification (20Q%). No harm to units | confirmed |

### Terrain and movement
| Spell | Effect | Status |
|---|---|---|
| Grow / Wither | every brush/forest layer in the hex gains / loses A levels (0-5; Wither clears a layer it exceeds). A = Ranger CINT(RND*P)\2+1, Priest \4 (Wither \2), Mage \5+1 (Wither \5); -1 past medium and short | confirmed |
| Mud / Dry | Mud: the top mud-or-empty layer becomes mud +A (0-5). Dry: every mud layer loses A, cleared if exceeded. A as for Grow (Ranger \2+1, Mage \5+1 / \5) | confirmed |
| Bridge | short range: a path (type 12) across the water in the target hex, from the first open hexside to the first open one past the water; fails on buildings, walls, roads or an existing crossing, or with no free layer | confirmed |
| Tower | no aiming: a fort (type 7) on the caster's own hex, strength (P-12)\6 for a Ranger, (P-9)\5 otherwise; needs level or type 1/5 ground and no buildings, walls or deep water above the free layer (layer 1 is overwritten if none is free). "Tower Placed. n" | confirmed |
| Teleport | long range: the caster's whole stack goes under the target hex's (empty or friendly; weights by hits²/full within the stacking limit); dug-in units lose it; they look around on arrival | confirmed |
| Gate | no aiming: a unit of type 110/111 (112/113 above level 36) at the bottom of the caster's stack, if the roster has room ("Unit Gated.") | confirmed |

## Notes for a port
- The two side protection slots (Bless, Prayer) are the same per-side values that
  feed the melee and missile hit chances in COMBAT.md.
- Disintegrate reaches outside the battle: it can lower a city's Structure and
  Fortification, the same city table ARAGON keeps.

## The computer's choice of spell (6B72h-7124h, confirmed)
N = spells known = MIN(level, 2·spell points); spell points are roster word 6, which starts at 9.
A caster must have status bit 4, which is set at each turn's recovery and cleared by casting.
"target" means an enemy is in sight. "fresh" means the group hasn't acted yet this turn (8AACh = 0).
"own city" means the battle is at one of your cities (status < 100).
Each line is checked in order, with a fresh RND for each. The first that passes is cast.

| Ranger | Priest | Mage |
|---|---|---|
| no target, .25, N≥3: Light | fresh, .5, N≥12: Disintegrate | .25, N≥12: Gate |
| target, stamina<75, .2, N≥6: Vigor | own city, fresh, .35, N≥11: Cure | no target, .25, N≥1: Light |
| target, morale<75, .25, N≥7: Rally | target, .5, N≥7: Fear | fresh, .25, N≥11: Disintegrate |
| target, .35, N≥10: Fear | target, .25, N≥4: Exhaust | own city, fresh, .25, N≥9: Quake |
| target, .4, N≥5: Mud | .3, N≥8: Prayer | target, .4, N≥4: Fear |
| target, .45, N≥8: Exhaust | target, .35, N≥5: Bless | .4, N≥8: Pyro |
| | morale<75, .5, N≥3: Rally | target, .5, N≥5: Mud |
| | target, stamina<75, .5, N≥1: Vigor | target, .5, N≥2: Slow |
| | | target, .5, N≥3: Confuse |
| | | fresh, .5, N≥7: Haste |

The computer never casts Heal, Bridge, Tower, Teleport, Grow, Dry or Wither.
Aimed spells use the AI's target hex and must be within long range, 3P + 6 in the missile range units;
Disintegrate needs short range.

**Gate (8EB6h)** brings a type 110 or 111 unit (112 or 113 above level 36) into the caster's hex,
with no moves, morale 150 and 9 spell points.

## In the port (battle.c)
Every spell is in. Rally, Vigor, Cure and Haste act on the caster's own hex.
Every handler now follows the hand-cleaned code (decomp/clean/HEXWAR/spells.bas). Pyro's
message is "Pyro n hits."; it hits enemy stacks only, every unit in them.
