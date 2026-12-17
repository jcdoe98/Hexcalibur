# Battles: how a fight is set up, fought and paid for

Addresses: A = ARAGON.EXE, H = HEXWAR.EXE, S = SWORD.EXE (image offsets).
COMBAT.md, MOVEMENT.md, AI.md and SPELLS.md hold the formulas traced earlier. This file
covers what connects them and lists what the port does.

## Sides
There are four sides, 0–3. You are always **side 3**.
Sides of the same parity are **allies**: 0 with 2, and 1 with 3 (FN 1B1h: `(a XOR b) AND 1 = 0`).
A side takes part only if it has an army name.

## Setting up (script opcodes 20–29, A 7D91h)
| op | operands | effect |
|---|---|---|
| 20 | A, B | new battle. Visibility = A (8848h), earliest quit turn = B (884Ah) |
| 21 | ARG, raw ka pa, name line | current side = ARG, deploy box at (ka, pa), army name |
| 24 | raw ka pa | move the deploy box |
| 22 | ARG, A, B | ARG = unit type, A men-units (count), B = arrival turn |
| 23 | ARG, raw ka pa, B, name line | enemy character: type ARG (21–39), class ka, level pa, arrives turn B |
| 25 / 26 | raw ka pa, map line | your army joins as side 3 at (ka, pa); 26 = characters only. The map is TERRAIN\\<line>.HTZ. A blank line means: the terrain under the army (ARAGON DATA 727–730, by world map code − 100) or the city's own map. Then the battle runs |
| 27 | A, B | push the moving army one hex in direction CINT(A+B) (1-6), free; 0 just ends the move (see WORLD_MAP.md) |
| 28 | ARG | the end of the game: the ruler's men = ARG (0 wounds, −1 pox, −2 assassin), then GAME OVER (9D0Bh) |
| 29 | A, B | losses to your army: `CINT(men·amount / (50 + men + men·RND))`, +1 if amount > 100·RND; the ruler is spared |

Operand kinds used around battles:
* **9:** world map code at the army, `|MAP(3,y,x)|` from ARAGON.HTZ.
* **42:** last battle score (8D20h).
* **43/44/45:** per side caution, control radius and VP weight (884Ch + 2·(side + 4·n)).
* **46:** per side war chest (2A24h, single; side 3 = treasury).

The battle list (A2312h) has rows: side, count, type, arrival turn, x0, y0. A unit lands at a random
spot in the 5×5 box from (x0, y0). Its row comes from field 2 (H 23AAh).

**Unit types 125–159** come from SWORD DATA 11272–11306 (templates such as "Spear-3", "Cav-6").
* Men = CINT(DATA · (opponent difficulty + 2) / 5).
* XP = (XP per level · level + 500) · the template's men (read back from the runtime's
  temporary at 8BA2h), so a template is about the level its name says, a little more for
  the 500.

## A side's turn (H 0C78h)
1. Units due this turn are placed (1DB8h).
2. Victory points are recomputed (2ACFh). Bless is cleared and Prayer decays to 3/4.
3. The side moves: the computer, or you.
4. Recovery (24E7h), for each unit of that side:
   * Regeneration: hits += field 17, up to the maximum.
   * Stamina += 20·moves left/Move.
   * Morale += (Bless + Prayer)/2, capped at 50 + hit%.
   * A unit with more than half its moves left gets stamina +20 and morale +10.
   * New moves = (stamina + 25)% of Move, at most 100%.
   * Characters lead (2842h): friendly units within 1 + L(11−class)/4 hexes gain
     morale · B / 100, where B = (class−4)·L/4 (×2 Priest, ×½ Mage).

A turn is all four sides in turn. The battle stops after turn 24, when one alliance is gone, or by quitting.
You may quit from the earliest quit turn on, or when the enemy is down to 10%. Quitting before that is a retreat, which halves your VP.

## Victory points (2ACFh)
For each side s, with its ally a = s+2 and enemies s+1 and s+3:
```
pos[s]   = Σ hits · w / MAX(1, R²),  w = MIN(R, R − dist(hex, 12,12) + 1) when > 0
ratio    = enemies' starting hits / (own + ally starting hits);  f = ratio if > 0.5, else 1
adv      = (ownFraction − enemyFraction) · f   if positive, else 0
VP[s]    = CINT((pos[s]·(1 − (turn−16)/32) / startHits[s] + adv) · weight[s] / 2)
score(s) = VP[s] − VP[s+1] − VP[s+3] + VP[s+2]/2
```
The score's thresholds are 250 / 150 / 75 / 0 / −75 / −150 / −250, for Total, Conclusive, Decisive and Marginal
Victory, then Marginal, Decisive, Conclusive and Total Defeat.

## After the battle (A 6A14h)
score = VP3 − VP2 − VP0 + VP1/2. Then, for each of your units:
```
pct   = CINT(hits left / field 1 · 100)
loss  = CINT((0.5 + RND) · (100 − pct) · men / (2·level + 150))
if score < 0:  loss = CLAMP(CINT(RND · (1 − score/100) · loss), 0, men)
```
* A character with any loss dies "from wounds", and that includes the ruler: if he dies
  (or has level 0) the game ends (73DAh).
* A unit loses the men, and its XP shrinks in proportion.
* XP gain = score · men · (1 + RND) (none if negative), then ×0.7 for units and ×0.85 for heroes. It is ×1.25 more when the city was hostile.
* The design calculator then sets the new level. The summary line says "gains n level."
  ("gains n spell!" for Rangers, Priests and Mages up to level 12), "loses n level" or "okay.".

Then the totals ("Total Men Killed", "Commanders Killed") and the outcome (7086h):

| where | result | effect |
|---|---|---|
| city, score ≥ 50 | status becomes V11 row 8 if that makes it yours or no longer an enemy | "You have CONQUERED x!" |
| | V11 row 8 is 300-399 and the city was yours | "Successful DEFENSE of x!" |
| | otherwise | "You have WON the battle for x!" |
| city, score ≤ −50 | V11 row 8 is 300-399 and the city wasn't an enemy's: status becomes it | "x has FALLEN!" |
| open country | score ≥ 50 / score < −50 | "You have WON the BATTLE!" / "You have LOST the BATTLE!" |

V11 row 8 is set by the scripts before the battle: the status the city takes if the battle
goes that way. A win (score ≥ 50) also brings treasure: (100 − E0)% of side 0's gold plus
(100 − E2)% of side 2's, where E is each side's "% effective" from HEXWAR (88ACh).

Last, at a city, if score − 100 > RND · 150, a character joins free ("Your good showing has
attracted a Character who will serve you.", Hire at 3707h with 8C0Ch = 0).

## Roster words in battle (H 2208h)
| word | meaning |
|---|---|
| 0 | next unit in the hex |
| 1 | side·256 + type |
| 2 | hits (starts at field 1) |
| 3 | moves (field 5) |
| 4 | stamina 100 |
| 5 | morale 100 |
| 6 | ammo 9 |
| 7 | status 4 |

Status bits:
* 1: entrenched
* 2: shaken
* 4: fresh this turn

## Hand to hand: the odds (9ABBh)
R = (attackers' hits + stacking) / (defenders' hits + stacking + 1), clamped to 0.01–100.
The rest is in COMBAT.md. Units attack into the enemy's hex.
* The defender holds if 50 + defMorale + 50/R − 100·RND ≥ attMorale.
* If it doesn't hold, it retreats near the line of attack (up to 8 tries); otherwise it stays.

## Missile fire (5D5Bh)
Range is measured as 3·hexes − 1, in the same units as fields 14–16. The defence term is
CINT(Σ(field 4 · figures − 2·figures if entrenched) / figures · 10).
* Each firer costs Move/2 moves, a little stamina and 1 ammo.
* The total is shared: each target unit takes
  `INT((20 + 10·field4 + terrain − blessings + 60·RND − defence) / MAX(5, terrain + 50) · total)`.

## Damage to a unit (6726h)
* Hits drop, and stamina drops by pct/10.
* Morale drops by (2 + 2·RND) · X. The compiled code reads X from a temporary last written in FN STACKPTS,
  which looks like a bug. The port uses pct/10; `SOA_LITERAL_MORALE_HIT` switches to the literal.
* Fear can shake a unit below morale 25; missile hits can't.

## Battle controls (the API in soa.h)
A front end plays side 3 like this:
```
b = soa_battle_begin(s, d, io, 3);
my_turn = soa_battle_advance(b);            // computer sides move; 1 = your turn, 0 = over
while (my_turn) {
    ... orders ...
    my_turn = soa_battle_end_turn(b);       // your recovery, then the others
}
soa_battle_result_get(b, &res); soa_battle_free(b);
```
Set `io->battle` to your function to take over the scripted battles. Return 1 after filling `res`; the
core then applies the aftermath.

**Reading the battle:**
* `soa_battle_get_info`: turn, VPs, hits, Bless/Prayer, treasury and whether quitting counts as a result.
* `soa_battle_unit`: hits, men, moves, stamina, morale, ammo/spell points, status, ranges, can_cast and can_fire.
* `soa_battle_units_at`.
* `soa_battle_cell`, `soa_battle_elevation` and `soa_terrain_name`.
* `soa_battle_step_cost`, for previewing a move under the cursor, and `soa_battle_step_cost_from` for the same step from any hex (route planning; -3 means enemies there).

**Orders.** Units given together must share a hex.

| Order | Rule |
|---|---|
| `soa_battle_move(units, dirs, force)` | a path of directions. A step is allowed while the moves spent are below the smallest moves left (×1.5 when forced). Force costs 10 morale per Move spent. Entering water, blocked hexsides, enemies or an over-stacked hex stops it |
| `soa_battle_fire(units, x, y)` | missile fire at an enemy hex within long range and in line of sight |
| `soa_battle_attack(units, dir, type)` | hand to hand into the next hex. `soa_battle_attack_types` says what's allowed: Hand needs a move left, Charge half the Move, Overrun three quarters and mounted units (approx.) |
| `soa_battle_cast_spell(caster, n, x, y)` | spell n of the caster's list. Needs half its Move left and must be fresh this turn |
| `soa_battle_entrench(units)` | needs half the Move. Costs half the Move and sets status bit 1 (4C14h) |
| `soa_battle_supply(units, commit, &cost)` | ammunition and spell points up to 9 (10 max). Costs field 7 · figures · amount / 10 from the war chest, and adds 5 morale per point. The computer does this as its opening move, 5 points a unit (B213h) |
| `soa_battle_place(unit, x, y)` | on turn 1, before a unit moves: any hex of its 5×5 deploy box without enemies |
| `soa_battle_automove(strategy)` | AutoMV: the computer finishes your turn as Fanatic (0) up to Defense (3) |
| `soa_battle_quit` | a result if `can_quit`, otherwise a retreat (your side's and your ally's VP halved) |

Bridge (8B57h) lays a Path across a river hex at short range. Tower (8D45h) puts a Fort on open ground,
with strength (P−12)\6 for a Ranger and (P−9)\5 for a Priest. Teleport (933Eh) moves the caster's hex to a
free or friendly hex in long range and ends any entrenchment.

The CLI has a text version: `-p` lets you play every battle by typing orders (`map`, `units`, `move 9,10 2 2 3`,
`fire 11 12 12`, `attack 9 5 2`, `cast 8 2 12 12`, `auto 1`, `end`, `quit`...).

## What the port does not do yet
* **Supply, entrenching, and looting by monsters:** not implemented.
* **Approximated:**
  * The AI's threat estimate T (B03Bh) is taken as 0.
  * Line of fire (C345h) is reduced to a simple height check.
  * Hexside walls and rivers are not in the combat terrain modifier.
  * Battle AI groups sweep the map in one of the four original orders, picked at random.
* **Monster looting:** not ported.
* **Approximated, player side:** the rules for which attack types are offered, and the exact line-of-fire test.
* **Saving:** the world map is read from ARAGON.HTZ but is not saved yet.
