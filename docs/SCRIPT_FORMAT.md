# Sword of Aragon script files (AFTER BATTLE EVENT GENERIC INFO INVASION RANDOM SPECIAL WEATHER)

All addresses are ARAGON.EXE image offsets (file offset = image + 200h).
"Confirmed" = read from the code. "Likely" = inferred from how the scripts use it.
See GAME_STATE.md for what the variables mean.

## Text tokens (confirmed, routine 97D6h)
Byte c >= 94h expands to 'acehinrst'[(c-94h)/12] + ' adehilnorst'[(c-94h) mod 12],
except these fixed strings: A2 ve, A6 ll, A7 on, A9 or, AA ou, B8 "y ", BA "d ",
BC ing, BE "ly ", BF "and ", C3 "of ".
Placeholders: & player name, $ current city, # number, ~ chronicle marker.

## Control lines (confirmed, parser 7AC8h)
Base-96 numbers: digit = (byte-32) AND 127, high bit ends a number,
first digit >= 48 means negative (subtract 48).
Layout: OP ARG [kindA paramA] [kindB paramB]

## Execution model (confirmed, 7955h)
Run line by line. Skipping = reading and discarding the next N lines.
Opcodes 10-13 use operand A as the value and operand B as the destination.
Writes from the WEATHER file to certain city stats apply to every city.

## Operand kinds (evaluator 85B8h)
-1 none (value 0)       20 literal p           21 random 1..p
22 month+p              23 year+p              24 year*12+month+p
25 [7A42h]+p            8  current city number 9  map cell at party position
0-6  city sector stat: sector = kind (Agric..Fort), param = column
10   city stat V10 row p (1 Morale, 2 Loyalty, 3 Health, 4 Tax, 5 Store, 6 Trade, 7 Recruit)
11   city stat V11 row p
12/13 V10/V11 row 8 of city p (script event state)
14 Population   15 Income   16-19 globals 7A44h-7A4Ah   30 Gold (likely)   31 [7A50h]
32/33 player record fields  34 [8D6Eh]  35-38 player flag bits 1/2/4/8
40 [8D6Ah]  41 [8D6Ch]  42 last battle score  43-45 per side caution / radius / VP weight
46 per side war chest  9 = |world map layer 3| at the current hex (22D0h/22D2h); writing kind 9 sets it (see WORLD_MAP.md)

## Opcodes
 0 n   PRINT next n text lines (confirmed)
 1 n   CHRONICLE: n lines go to the "~:" history log (likely)
 2 n   MENU: n lines "skip,label"; chosen label's skip is applied (confirmed shape)
 3 n   SWITCH on A+B: n plain lines "skip,limit"; first limit >= value wins (confirmed)
 4 n   SKIP n lines IF A > B (or unconditionally if A is absent) (confirmed)
 5     restart the current file IF A > B, or always when A is absent (confirmed)
 6     PICTURE: next line names a graphic, e.g. "magic" (likely)
 7/8   draw an icon at x,y via the WINDOW user library (likely)
10     B := A   (confirmed)
11     B += A   (likely)
12     B changes by A percent (likely)
13     only used with kind 46 (unknown)
20-29  battles: see BATTLES.md (confirmed, ARAGON 7D91h)
-1     END (confirmed)

Check: GENERIC's "low morale" event fires from `SWITCH on Morale + Loyalty`
with limit 99, which matches its text ("Low morale in $ has caused...").
