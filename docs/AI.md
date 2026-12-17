# Sword of Aragon: the battle AI (HEXWAR.EXE)

Addresses are image offsets. "Confirmed" = read from the code. "Likely" = inferred.
The same code moves computer armies and, with AutoMV on, your own units.
[8A68h] is nonzero when the computer controls the current side.

## 1. Strategy (0FA5h-1036h, confirmed)
At the start of a battle each army picks Fanatic, Attack, Moderate or Defense.
That sets a per-side base caution value (DS:884Ch + 2*side):

| Strategy | base caution |
|---|---|
| Fanatic | 0 |
| Attack | 5 |
| Moderate | 10 |
| Defense | 15 |

## 2. Each unit's caution G, recalculated every turn (468Fh-478Eh, confirmed)
```
G  = base + [8A6Ch] - [8AD6]/50 + field2        (field 2 = the unit type's morale modifier)
G += 3  if side strength [8A1C] < 1/2 of [893E]
G += 3  if [8A1C] < 1/4 of [893E]
G += 4  if [8A1C] < 1/10 of [893E]
G  = clamp(G, -10, 20)
cautious mode if G >= 5
```
[8A1C]/[893E] look like the side's current and starting strength (likely), so an army
grows more careful as it loses men: up to +10 when it is down to a tenth.
[8A6Ch] and [8AD6] are not identified yet.
G is the same value the hand-to-hand code uses to decide whether to attack (COMBAT.md).
Higher G means fewer and gentler attacks.

## 3. Picking a target (369Bh-391Bh, confirmed)
The unit scans every hex within visibility/3 hexes (visibility = [8848h], the value
the Light spell raises). For each hex holding enemies:
```
S = total current hits of the enemy units in the hex
E = S * (0.75 + 0.5*RND)                          (a fuzzy estimate of their strength)
d = 3 * hex distance                              (must be within visibility)
cautious unit:   switch to this hex if E < best E
aggressive unit: switch to this hex if E > best E
in both cases only if  d - bestDistance < 5 * RND * RND
```
So **aggressive armies go for the biggest enemy stack in sight, and cautious ones
pick off the weakest**. The random distance allowance stops units chasing something far
away when a target is close, and the fuzzy strength keeps them a little unpredictable.
If nothing is found within about 316 hexes (d > 950), the unit has no target.

## 4. What the unit does (478Eh-4A3Ch, confirmed order)
Checked top to bottom. The first that applies wins. d = 3 x distance to the target.
1. If the target is within reach (0 < d < G + 10), size up the threat T (GOSUB 391Eh
   and B03Bh; not traced)
2. One-off opening action on the side's first decision (GOSUB B213h; not traced)
3. 35% chance of a special action when allowed (jumps to 4D22h; probably a spell)
4. In a city battle: 50% chance to loot when allowed and the city's population is above 50
   ("Monsters Looting", "Monsters kill ... people"). Likely limited to monster armies
5. **Charge in to melee** if  2G - 10*[8AAA] < T  and  0 < d <= G/2 + 5
6. Work out a shooting distance  F = short range + RND*(G/2 + 5) + [8A38]*(adjust),
   then:
   - **cast a spell** if 0 < d <= F and the unit can cast (and hasn't yet this turn)
   - **fire missiles** if 0 < d <= F and the unit has missiles
   - **fire missiles** also if  50*[8AAC] + G > T  and  d > F/2
7. Otherwise **move**: if 50 + 50*RND > [8ADA] the unit uses a **Force** march, with
   its movement budget x1.5. If not, it makes a Normal move. The move itself runs at 5159h.

## What this adds up to
- Strategy matters a lot. A Fanatic unit (G = 0) charges as soon as the threat value T
  is above 0. A Defense unit (G = 15) charges only when T is above 30, so it usually
  shoots or moves instead, and it picks weak targets. (The charge distance G/2 + 5 grows
  with G, but the T threshold matters more. How T is computed isn't traced yet.)
- Losses make every army more careful. A Fanatic army down to a tenth of its strength
  behaves like a Moderate one (0 + 10).
- Units with a bad morale modifier (e.g. cavalry -5, Aragon and the Dragon -10) are
  *more* aggressive than their army's strategy.
- Visibility limits what the AI can see, so the Light spell widens its search too.

## Not traced yet
- The threat estimate T (391Eh, B03Bh)
- The movement itself (5159h onward): pathing and terrain costs
- The special action at 4D22h and the opening action at B213h
- [8A6Ch], [8AD6], [8AAA], [8AAC], [8ADA] and the permission flags [8AC2]-[8AD4]
