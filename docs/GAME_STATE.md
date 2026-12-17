# Sword of Aragon: game state layout

Addresses are ARAGON.EXE data-segment offsets (DS). Code addresses are image
offsets (file offset = image + 200h). "Confirmed" = read from the code.
"Likely" = inferred from scripts or context.

## Save files (save routine at A2F0h-A9AAh)
A save slot is a letter A-Y. Each slot writes several files:
- `.HS?`  main state, written with BASIC `WRITE #3` (plain comma-separated text)
- `.HR?`  random-access records, 100 bytes each, fields 16/4/40/40 bytes (roster, likely)
- `.HT?` the world map, BSAVE of MAP() (confirmed, see WORLD_MAP.md); `.HI?` a small extra block (not traced)

### .HS layout (confirmed order)
```
line 1: Year, Month, [7A38], [7A3A], [7A3C], [7A3E]      (7A38/7A3A = map scroll, 7A3C/7A3E = current hex x, y)
line 2: [7A40], [7A42], [7A44], [7A46], [7A48], [7A4A]
line 3: Gold (float 7A4C), [7A50], float [7A52], float [7A56]
then for each city 0-19:
  name$, Population (float), Income (float)
  V10 rows 0-3 / rows 4-7 / rows 8-10     (3 lines)
  V11 rows 0-3 / rows 4-7 / rows 8-9      (3 lines)
  7 lines, one per sector (Agric..Fort), 8 values each
then "city 20" (global): V10 rows 8-10, V11 rows 8-9
```

## Per-city data (20 cities)
| Array | DS | Meaning | Source |
|---|---|---|---|
| name$ | 7A5A | city name | confirmed (save + scripts) |
| Population | 7AAA (single float) | population | confirmed (status screen label) |
| Income | 7AFA (single float) | income; shown as "Tribute" for vassals | confirmed (labels) |
| V10[row][city] | 7B4A, 21 x 11 ints | main stats, see rows below | confirmed |
| V11[row][city] | 7D18, 21 x 11 ints (rows 0-9 saved) | second value printed beside each V10 stat | confirmed |
| T[param][sector][city] | 7EBC, 8 x 7 x 20 ints | economy by sector | confirmed |

V10/V11 rows (from the CITY STATUS screen, code 0AA0h-0D60h):
| row | V10 | V11 |
|---|---|---|
| 0 | ? | population change |
| 1 | Morale | (beside Morale) |
| 2 | Loyalty | (beside Loyalty) |
| 3 | Health | (beside Health) |
| 4 | Tax rate % | |
| 5 | Store (GP) | (beside Store) |
| 6 | Trade (GP) | (beside Trade) |
| 7 | Recruit | (beside Recruit) |
| 8 | script event state (likely) | |
| 9-10 | ? | |

Column 20 of each row is a global slot rather than a city.
Script kind 12 reads V10 row 8 of city p ("EVENT_STATE[city p]").

Sectors (CITY DEVELOP screen, 1C60h; names match DATA lines 764-766):
0 Agric, 1 Lumber, 2 Mining, 3 Manuf, 4 Commerce, 5 Struct, 6 Fort.
The screen columns are Prod, Tax, Devel, Resrc, Cost and Spend. Production uses
param 0, 2 and 4 together with population. The exact param-to-column map is not done yet.

## Globals
| DS | Meaning | Source |
|---|---|---|
| 7A34 | Year | confirmed (script kind 23, save) |
| 7A36 | Month | confirmed (kind 22; WEATHER switches on it) |
| 7A38-7A3E | map scroll x, y; current hex x, y (22D0h/22D2h) | confirmed |
| 7A42 | script kind 25 base | ? |
| 7A44-7A4A | script kinds 16-19 | ? |
| 7A4C | Gold (float) | likely (merchant gift +500 goes here) |
| 7A50 | script kind 31 | ? |
| 8A0C | current city index | confirmed |

## Still unknown
- Script kinds 40-46 (heavily used around battles; 44/45 are set per army side)
- V10 rows 0, 9, 10 and what the V11 column means for each row
- Sector param columns
- Which WINDOW.EXE routine each user-library call number reaches
