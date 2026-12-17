# Armies, unit design and upkeep

Addresses are SWORD.EXE (S) or ARAGON.EXE (A) code offsets. Constants are MBF singles
read from the data segment (SWORD DS base −2D20h, ARAGON 44C0h).

## Arrays

| Address | Name | Index | Notes |
|---|---|---|---|
| 231Eh | NAME$(t) | type | unit / character name |
| 259Eh | TYPES(f, t) | t·20 + f | per-type stats, 20 fields |
| 25AAh | DESIGN(f, i) | i·20 + f | per-design record, i = FN108(t) |
| 25B6h | XP!(i) | i | single: experience |
| 26B4h | EQ(k, item, cat) | (k·6 + item)·10 + cat | equipment table |
| 2306h | ROSTER(w, u) | w·[2310h] + u | map units: w0 next, w1 side·256+type, w3 moves, w7 state |
| 22FAh | ARMY(x, y) | y·[2304h] + x | first roster entry of the army on that hex |

FN 108h: `i = t` for t ≤ 39, else `t − 19`.
Type numbers: 1 the ruler, 2–20 heroes, 40–99 your units, 100–124 fixed types.

## Two difficulties

Character creation asks twice. **Opponent difficulty** goes to 8966h and scales the
fixed types' hits: `hits = CINT(DATA · (opp + 1) · 0.25)` (Easy ½, Average ¾, Expert full).
**Economic difficulty** goes to 22C8h; it's the one the new-game city setup uses.

## Equipment table (S 2769h, RESTORE 10029)

Ten categories: Unit, Armor, Shield, Weapon, Pole, Missile, Bow, Horse, Barding,
Character. Each is a name and a count, then one row per item (items numbered from 1;
0 means none) with seven values k = 0–6:

| k | Meaning |
|---|---|
| 0 | classes allowed to use it (bit mask) |
| 1 | requirement mask |
| 2 | cost per man |
| 3 | training cost per man per level |
| 4 | upkeep per man |
| 5 | load (+) or carrying capacity (−) |
| 6 | XP per level (Unit and Character rows) |

## Design calculator (S 2D79h = A AC8Ch, identical code)

Inputs: class c, equipment slots 1–8 (armor, shield, weapon, pole, missile, bow, horse,
barding), men, XP. MIN is FN 3Dh; `\` is integer division; CINT rounds halves to even.
TYPES 1–19 are cleared first, then:

* **Level** L: units `INT(XP / (EQ(6,c,0) · MAX(1, men)))`, characters `INT(XP / EQ(6,c−5,9))`. DESIGN 15.
* **DESIGN 10–12** (cost, training, upkeep): sums of EQ k = 2–4 over the class row and the 8
  items. Positive k = 5 values add to *load*, negative ones to *carry*.
  * Ruler discounts: a Warrior pays ×0.5 for classes 1–2. A Knight pays ×0.75 for classes 2–3,
    and a Ranger ×0.75 for classes 4–5.
* **18** = c·256 + L.
* **1 (hits) and 2**:

| c | hits (1) | field 2 |
|---|---|---|
| 1 Infantry | (MIN(L,10)+3)·men | 4 − armor − 2·pole − L\3 + 3·missile |
| 2 Mtd.Inf | (MIN(L,12)+4)·men | 6 − armor − L\4 + 4·missile |
| 3 Cavalry | (MIN(L,12)+5)·men | 4 − 2·armor − L\4 |
| 4 Bowmen | CINT(men·(MIN(L+1,10)/3 + 1)) | 6 − L\5 + bow |
| 5 Ho.Bow | CINT(men·(MIN(L+2,10)/2 + 2)) | 8 − L\5 + bow |
| 6–10 | h·(L + MIN(15, L+1)), h = CINT(7 − c/2) | Warrior 4 − 2·pole + 2·missile, Knight 8 − 2·armor, Ranger bow + 4, Priest 4, Mage L\5 + 6 |

* **3, 4 (armour):**
  * Field 3 = 9 − 2·armor − [shield > 0] − [shield > 1].
  * Field 4 = 9 − 2·armor − 2·([shield > 0] + [shield = 2]).
* **Weapon** w:
  * w ≥ 4: field 9 = (MIN(10,L)+w−1)·men, and a Halberd adds 4 to field 10.
  * w = 1–3: field 9 = CINT(men·(w/2 + MIN(10,L)/2 + 1)).
* **8:**
  * Units: (MIN(8,L)+5)·(8−c).
  * Characters: (MIN(8,L)+5)·(12−c) + 10.
  * Warriors and Knights then multiply field 9 by (MIN(10,L)/2 + 1).
  * Priests and Mages: field 10 += 11 − c.
* **Pole** p > 0: field 9 += men·(p+1) and field 10 += 2.
  * Pike: field 10 += 4 more.
  * Lance on Cavalry: field 9 += MIN(12,L) + 4.
  * Lance on a Knight: field 9 += men·(MIN(8,L)\2 + 2).
* **11:**
  * c ≥ 9: MIN(15,L)·(c−6) + 12.
  * c = 4–8: 2·MIN(10,L) + 20.
  * Otherwise: MIN(15,L) + 15.
* **Missile** m:
  * Field 12 and field 7:
    * Thrown: field 12 = CINT(1.5·men), field 7 = 3.
    * Javelin: field 12 = men, field 7 = 2.
    * Sling: field 12 = CINT(0.75·men), field 7 = 1.
  * Field 13: +1 for Thrown, +2 for Javelin.
  * Fields 14/15/16 = m, 2m, 3m.
  * A Warrior adds MIN(20, 2L)/2 to field 12.
* **Bow** b:
  * Field 7 = CINT(b/2).
  * Field 12 += men.
  * Fields 14/15/16 by bow:

    | Bow | 14 | 15 | 16 |
    |---|---|---|---|
    | X-bow | 5 | 11 | 26 |
    | Short | 2 | 8 | 17 |
    | Long | 5 | 14 | 29 |
    | Compound | 8 | 17 | 32 |
* **Characters:**
  * **Ranger:**
    * Field 7 += MIN(20,L).
    * Field 9 = 5·field 9 + 2.
    * Field 12 += 2·MIN(12,L) + 4.
    * Without a bow, fields 14/15/16 = CINT(L/2+2), L+3, 2L+5.
  * **Priest:**
    * Field 7 = 6·MIN(20,L) + 10.
    * Field 17 = CINT(MIN(20,L)/2 + 1).
    * Field 9 = 5·field 9 + 2·MIN(20, 2L).
    * Field 12 = MIN(15,L) + 10.
    * Field 13 += 3.
    * Fields 14/15/16 = CINT(L/2+2), L+4, L+4.
  * **Mage:**
    * Field 7 = 8·MIN(20,L) + 10.
    * Field 9 += 5·MIN(10,L).
    * Field 12 = 2·MIN(15,L) + 10.
    * Field 13 += 2.
    * Fields 14/15/16 = CINT(2L/3+2), L+3, CINT(1.5L+4).
* **Horse** h:
  * Field 4 = CINT(field 4 + (h+1)/2). The compiled code really adds half a point even with no horse.
  * Cavalry, Knight or Ranger with h > 1: field 9 += men·h/2.
  * **6 (stacking points per man)** = 2 on foot, h + 3 mounted.
  * Mounted Cavalry and characters: hits += men·h/4.
* **Barding** d > 0: field 3 −= d and field 4 −= 1. Mail barding takes one more point off field 3.
* **5 (movement)**:
  * Base 16 on foot, 39 − 3h mounted.
  * Field 5 = MAX(2, CINT(base · (1 − load / MAX(1, carry)))).
* **19 (abilities)** = c·256 plus bits:
  * Classes 3, 5, 7 and 8:
    * 80h with barding > 1.
    * 10h with a Small shield, 20h with a Kite.
    * Then 5 with a bow, otherwise 4 with a lance, otherwise the weapon number.
  * Other classes:
    * 80h with a horse.
    * shield·16.
    * Then 8 or 9 with a bow (9 for Long and Compound), otherwise pole + 5 with a pole arm, otherwise the weapon.
  * Types 1, 21 and 31 add 500h.
* **The ruler's special items** (DESIGN(9,1)):
  * Bit 1: field 3 −2, field 4 −4.
  * Bit 2: field 17 +5.
  * Bit 4: hits ×1.2.
  * Bit 8 (class item, also kept equipped):
    * Warrior: field 8 +20, field 9 +10.
    * Knight: field 8 +10, field 9 +8.
    * Ranger: field 11 +20, field 12 +5.
    * Priest: field 3 −4, field 4 −2.
    * Mage: field 11 +20, field 12 +10.

Two values read from S 8BA2h / A 8EB6h are the runtime's floating-point temporary, holding a value computed just before: the character hits cap is CINT(15 − class/2), and the bow bonus adds CINT(men · (1 + bow/4)) to field 12.

## Unit menu (A 2F82h)

All orders apply to the units on the ruler's hex. Recruits come from the city there.
The stacking limit is 200 points per unit (field 6 · men).

| Order | Who | Rules and price |
|---|---|---|
| **Make** | new unit (types 40–99, at most 60) | class 1–5, n recruits (blank = all). XP = n·EQ(6,c,0)/2. Price n·DESIGN10. Then Equip. |
| **Equip** | units and characters | Items for slot k are offered when `EQ(1,item,k) AND mask = 0` (mask = OR of EQ(0) of the class and the earlier choices) and `EQ(6,item,k) ≤ unit level`. Barding only with a horse. Price (new DESIGN10 − old)·men (negative = refund). Moves left scale with the new movement. Not while training. |
| **Train** | units | ruler level > unit level, once per month. Price DESIGN11·(L+10)·men/10. Moves = 0. Next army phase: XP += 500·men. |
| **Reinforce** | units | n recruits. L' = level with n+men men. Price n·(DESIGN10 + DESIGN11·(L'+1)(L'+2)/20). |
| **Decommission** | heroes and units | n men (blank = all) go back to the recruits. XP ×(1 − n/men). Units refund n·DESIGN10. |
| **Join** | two units of one class | Price menFrom·(DESIGN10 into − DESIGN10 from), plus training from the joining unit's level up to the new level: Σ menFrom·(l+10)·DESIGN11/10. XP adds. |
| **Hire** | types 2–20 | needs slot ≤ 2·rulerLevel + 1. Level = INT(RND·rulerLevel/3 + 1), +1 for the ruler's class, clamped to 1 … rulerLevel−1. Kit as at the start. Price DESIGN10 + DESIGN11·L(L+1)/2. |
| **Name** | any | |

**Free hire** (A 7416h): "Your good showing has attracted a Character." It happens at the start of the ruler's turn in a city, when (8D20h − 100) > 150·RND.
* The class is rolled: below 30, the ruler's class; below 50 Warrior; below 70 Knight; below 85 Ranger; below 95 Priest; otherwise Mage.
* The hero is free.
* Random names join "Ash/Eth/Old/Ull" to "fury/ward/ring/inia".

Two leftovers in the original:
* Join computes the new level from 8C68h, Reinforce's count, instead of the joining unit's men. The port uses the men.
* The attrition divisor uses 8BEAh, the previous unit's level. The port follows that.

## Starting party

* **Ruler** (S 1640h): DESIGN(0,1) = class, level = 12 − class (Warrior 6 … Mage 2).
  It then runs the kit routine and the calculator.
* **Standard units** (S 1870h, only if you answer yes to "Do you want the standard units?"),
  RESTORE 7465 / 7475 / 7484 / 7493 / 7501 for Warrior … Mage:
  * Heroes: a count, then name and class. Level = `INT(RND · rulerLevel / 3 + 1)`, plus 1 if
    the class matches the ruler's, then clamped to 1 … rulerLevel − 1. Then kit (491Ch), calculator, join.
    Price `DESIGN10 + DESIGN11 · L · (L+1) / 2` comes off the gold.
  * Units: a count, then name, men, class and 8 equipment numbers. XP = men · EQ(6, class, 0) · 0.5
    (level 0). After the calculator: gold −= men · price, and Aladda's recruits −= men.
* **Character kit** (S 491Ch). Every character starts with Robe and Sword, then:
  * Armour: Ranger Chain; Priest Chain if L > 2·RND + 1, otherwise Leather; Warrior and
    Knight Mail; a Knight with L > 3·RND + 3 gets Plate.
  * Shield: Warrior Small, Knight Kite.
  * Weapon: Knight and Priest Mace, Mage Dagger.
  * Warrior: Spear, Thrown weapon, Medium horse, Leather barding.
  * Knight: Lance. At L ≥ 2, Heavy horse with Chain barding; otherwise Medium with Leather.
    Mail barding if L > 3·RND + 2, or if this is the ruler.
  * Ranger: Compound bow at L ≥ 5, otherwise Short; Medium horse, Chain barding.
  * Priest: Light horse, Leather barding.
  * Mage: Light horse and Leather barding if L > 2·RND + 2, or if this is the ruler.

## Army phase (A 559Bh), between the mood update and the new month

For every army on the map:

* `att = CINT(kind17 · 0.5)` if the hex has no city, or its city's status is over 299 (enemy).
  Kind 17 is 7A46h, which the WEATHER script sets.
* For each unit in the army:
  * **Upkeep:** `expenses += DESIGN12 · men · (level + 10) / 100`.
  * **Training:** if DESIGN 14 > 0, clear it and add 500 · men to XP.
  * **Moves:** roster word 3 = TYPES 5. If state bit 0 is set, use `MAX(1, CINT(move · 0.5))` instead.
  * **Attrition**, if att > 0 and this isn't the ruler:
    * `lost = CINT(men · att / (RND · L · 15 + RND · 60 + 75))`, halved if state bit 0 is set.
    * Add 1 more when `att > RND · 100`.
    * Characters print "<name> has died."
    * An emptied unit leaves the army.
  * Finally the design calculator runs for the unit, so a new level shows at once.
* At the end, if any men were lost, it prints "Attrition: N men."

Expenses start the phase at 0. At the end of the month, `gold = gold − expenses + income`.

## .HR file (A CE23h)

`OPEN name.HR AS #1 LEN = 100`, `FIELD 16 AS name$, 4 AS xp$, 40 AS design$, 40 AS types$`.
`PUT #1, idx` writes types 1–20 and 40–99, so records 1–80. Each record holds:

* the name, space-padded;
* MKS$(XP);
* 20 MKI$ DESIGN fields;
* 20 MKI$ TYPES fields.

Before writing, CDC7h copies each unit's roster moves and state into DESIGN 16 and 17, and its hex into DESIGN 18 and 19.
