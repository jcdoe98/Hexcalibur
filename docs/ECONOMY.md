# Sword of Aragon: the monthly turn and city economy (ARAGON.EXE)

Addresses are ARAGON image offsets. "Confirmed" = read from the code.
"Likely" = inferred. RND = random 0..1. All rounding is CINT (nearest).
Variable names follow GAME_STATE.md:
- V10 rows: 1 Morale, 2 Loyalty, 3 Health, 4 Tax%, 5 Store, 6 Trade, 7 Recruit, 8 city status
- V11 holds each row's change this month, which is what the status screen shows beside the value

## City status (V10 row 8; confirmed by how the month loop uses it)
| value | meaning |
|---|---|
| < 100 | your own city: fully simulated every month |
| 100-199 | vassal: pays its tribute (V10 row 0) into your income |
| >= 200 | not yours: skipped |
The scripts call this EVENT_STATE. INFO's quest-progress values (e.g. 91) are below 100,
so the event scripts and the ownership state share the variable (likely).

## Sector table T (per city, 7 sectors: Agric, Lumber, Mining, Manuf, Commerce, Struct, Fort)
Columns of the CITY DEVELOP screen (1DC2h-2040h, confirmed):
| param | screen column | monthly role |
|---|---|---|
| 0 | Devel | developed level: what actually produces |
| 1 | (not shown) | cost factor for development |
| 2 | Resrc | drifts each month (see step 2) |
| 3 | (not shown) | working copy of production, used by food and trade |
| 4 | (not shown) | people needed per level: Potential = Population / T4 + 1 |
| 5 | Spend | money put in this month; reset to 0 afterwards |
| 6 | Prod | production this month |
| 7 | Tax | tax collected from this sector |
Potential is capped per sector: Agric 60, Lumber 50, Mining 40, Manuf 30, Commerce 20,
Struct 16, Fort 10.
Cost (the screen's Cost column) = T1*(Devel+3)/3 if Resrc > Devel, otherwise T1*(Devel+4)/2.
(Where Devel itself goes up isn't traced; probably the development menu when Cost is paid.)

## Order of a month (59E4h-5BF0h, confirmed)
0. For each of your cities: mood update (5C10h, called at 558Ah; section 4 below).
   Then every city hex is visited (7624h): a city not yours with your army in it runs
   BATTLE again, and each of your own cities runs INVASION (the opening orc attack on
   your home city comes from here). The army phase follows (55ACh-59E0h, see ARMIES.md).
1. Month + 1; after December the year goes up.
2. Once Year (0 = 871) is past 907, January and February each have a 10% chance to
   kill the ruler (men = -1) and jump to the ending at 9D0Bh. The year can't get that
   far in practice.
3. For each of your cities: development and production (5DE7h, step 1 below).
4. Run the WEATHER, INFO and EVENT scripts once for the whole kingdom.
5. Vassals (status 100-199): their tribute is added to this month's income.
6. For each of your cities: run GENERIC (random city events), then
   taxes (68BFh), food and stores (63B5h), and the city report (618Dh).
7. **Gold += total income - expenses** ([7A52h] income, [7A56h] expenses = the army
   upkeep summed in the army phase: upkeep x men x (level + 10) / 100 per unit).

## 1. Development and production (5DE7h-618Ah, confirmed)
Work efficiency for the city this month:
```
E = 50 + Health - RND*Tax + RND*Loyalty + RND*Morale
```
For each of the 7 sectors (only if its Cost >= 1):
- **Resources (Resrc) drift:** if Resrc is above Potential, they shrink by one with chance
  (Resrc - Potential)*(10 - sector)%. Otherwise they grow by one with chance (10 - sector)%.
  Investing when Devel already equals Resrc also adds one.
- **Development (Devel):** paying into the sector (Spend > 0) gives gain +1.
  If Devel is above Resrc, a chance of (Devel - Resrc)*(10 - sector)/150 takes one away.
  **Winter:** in January and February there's a (10 - sector)% chance of losing one.
- Then `Resrc = Resrc + change` and `Devel = clamp(Devel + gain, 0, Resrc)`:
  development grows through investment, but never past the resources available.
- A gain lifts **Morale** by about (3 + RND)*gain and **Loyalty** by (0.5 + RND)*gain;
  losses lower Loyalty by about RND*loss/2.
- Spend is reset to 0.
(Corrected after building the port: an earlier version of these notes had Resrc and Devel
swapped in this step.)
Then for the five producing sectors (0-4):
```
season = clamp(2*sector + month - 2, 0, 16) / 16      (month 0 = January)
         x0.5 in November, x0.25 in December
Prod   = E * Devel * season
```
Agriculture has the strongest seasonal swing: nothing in January and February, building
through the year, then halved in November and quartered in December. Commerce is steadier.

## 2. Taxes (68BFh, confirmed)
```
Income = sum over sectors 0-4 of Prod * Tax% / 100     (each sector's share goes to T7)
```
The city's Income is added to the month's total.

## 3. Food, trade and stores (63B5h-68BCh, formulas confirmed, some names likely)
```
need      = (Population + Recruit) / 10
surplus   = (100 - Tax%)/100 * AgricProd - need
tradeCap  = (Manuf output + Commerce output) / (1 + 2*RND)
agricultural trade (Trade, V10 row 6) = surplus, limited to +/- tradeCap
    > 0: "Exporting N GP agric surplus."
    < 0: "Importing N GP agric prod."   (paid out of Manuf/Commerce output)
storage change = surplus - trade, but never more than the Store holds
    > 0: "Storing N GP surplus."    < 0: "Consuming N GP storage."
```
If the Store can't cover the deficit:
- "Food Shortage: lose N people", N = roughly RND x deficit / 20
- Morale, Loyalty and Health each drop by an amount scaled by the share of people lost
  (randoms in the ranges 25-75, 30-90 and 20-60, times losses per head)

Spoilage:
```
Store capacity = Struct level x 800                 (January to March)
               = Struct level x (800 + 1600*RND)    (other months)
Store above capacity -> "Lose N GP stores." with N = RND x the excess
```
Recruits regrow from the population, faster when Population is large compared with 50 x Recruit:
```
Recruit change = CINT(RND*(Population - 50*Recruit)/500 + (25 + RND*[8CC6h])/50), at least -Recruit
```
[8CC6h] is a scratch value: the last loyalty change the month code wrote (this city's
famine loss, else the last developed sector's gain this month, else the old loyalty
from the mood update).

## 4. Population, morale, loyalty and health
Population change (end of 63B5h):
```
growth rate = (RND*(Morale-50) + 2*RND*(Loyalty-50) + RND*(Health-80)) / 10240
Population += rate*Population - (recruit/shortage losses) (+10 when population is under 10)
```
Loyalty counts double, and Health must be above 80 before it helps.

The mood update at 5C10h runs first each month for every city you own:
```
Morale change  = (80*RND - Tax - Morale - Health)/4 + 40   (+ (35-Tax)/2 if Tax < 30)
Loyalty change = (Morale - Loyalty - Tax + 30*RND)/8       (+ (40-Tax)/4 if Tax < 25)
Health change  = (Morale - Health + Loyalty - 100)/16 + 2*RND
```
(Corrected after building the port: Morale depends on Tax, not Loyalty.)
These pull each stat toward a balance point. Low taxes help twice: under 30% lifts morale and under 25% buys loyalty.

## The report
618Dh prints the city's lines (storage, trade, shortages, spoilage) under "REPORT: <city>".
It pages the screen when it fills.

## The City menu (096Ah-1F0Fh, confirmed)
"City" on a hex whose city status is under 100 opens Develop / Conscript / Tax (0A17h).
Status 100-199 shows the vassal screen, 200-299 the ally screen; nothing else. Your army
doesn't have to be there.

**Tax (15D3h):** "Enter New Rate>", 0-80 only ("You must use a RATE from 0 to 80
percent."), stored in V10 row 4. Empty input leaves it.

**Develop (1990h):** pick a sector; its Cost comes from 1DC2h (the CITY DEVELOP screen):
- Resrc > Devel: CINT(CostF * (Devel + 3) / 3)
- otherwise, if the potential is above 0: CINT(CostF * (Devel + 4) * 0.5)
- otherwise 0: "You cannot develop <sector>"

Cost > treasury: "You only have N for development." Otherwise "Spending N to develop
<sector>?" and, if that sector's Spend this month is still 0, Spend = Cost and the gold is
paid. A second try in the same month does nothing. The month turns Spend > 0 into +1 gain.

**Conscript (16BCh):**
- Number = CINT(population / 20) (what "ALL", the default answer, raises)
- Cost = CINT(20 - (morale + loyalty + health) / 50) GP a man
- at most half the population ("You cannot Conscript that many.")
- price = Cost * n * MAX(1, CINT(n / Number)), so going past one batch doubles, then
  triples, the price per man ("You cannot afford that many.")
- after "Conscript Spend N GP ?": gold - price, Recruit (V10 row 7) + n, population - n,
  V11 row 0 - n
- unrest d = CLAMP(CINT((2.5 + 5 RND) * n * (250 - loyalty) / population), -50, 50);
  morale - 2d, loyalty - d. (The n is read back from the runtime's temporary at 8EB6h.)

## Not traced yet
- The ending at 9D0Bh
