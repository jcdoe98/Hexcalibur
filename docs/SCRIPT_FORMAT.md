# Sword of Aragon script files (AFTER BATTLE EVENT GENERIC INFO INVASION RANDOM SPECIAL WEATHER)

All addresses are ARAGON.EXE image offsets (file offset = image + 200h).
"Confirmed" = read from the code. "Likely" = inferred from how the scripts use it.
See GAME_STATE.md for what the variables mean.

## Text tokens (confirmed, routine 97D6h)
Byte c >= 94h expands to 'acehinrst'[(c-94h)/12] + ' adehilnorst'[(c-94h) mod 12],
except these fixed strings: A2 ve, A6 ll, A7 on, A9 or, AA ou, B8 "y ", BA "d ",
BC ing, BE "ly ", BF "and ", C3 "of ".
Placeholders: & player name, $ current city (nothing when the current city is not 0-19),
~ the date ("April 871"), # operand A (8DACh). PRINT evaluates its own operands first, so
`PRINT n A` shows A; in WEATHER, and in CHRONICLE, # is 0.

## Control lines (confirmed, parser 7AC8h)
Base-96 numbers: digit = (byte-32) AND 127, high bit ends a number,
first digit >= 48 means negative (subtract 48).
Layout: OP ARG [kindA paramA] [kindB paramB]

## Execution model (confirmed, 7955h)
Run line by line. Skipping = reading and discarding the next N lines.
Opcodes 10-13 use operand A as the value and operand B as the destination.
Writes from the WEATHER file to certain city stats apply to every city you own: the
map is walked column by column (8251h), and the current city ends as the last city hex.

Writes (915Ah): kinds 0-6 are floored at 0; kind 10 rows 1-7 and kind 14 also add operand
A to the V11 change; writing kind 8 makes that city current and moves the cursor to it
(V10 row 10 = 100·x + y). Kinds 20-25, 32-34 and 40-42 can't be written.

## Operand kinds (evaluator 85B8h)
-1 none (value 0)       20 literal p           21 random 1..p
22 month+p              23 year+p              24 year*12+month+p
25 [7A42h]+p            8  current city number 9  map cell at party position
0-6  city sector stat: sector = kind (Agric..Fort), param = column
10   city stat V10 row p (1 Morale, 2 Loyalty, 3 Health, 4 Tax, 5 Store, 6 Trade, 7 Recruit)
11   city stat V11 row p
12/13 V10/V11 row 8 of city p (script event state)
14 Population   15 Income   16-19 globals 7A44h-7A4Ah   30 Gold (likely)   31 [7A50h]
32 the ruler's level  33 the ruler's class  34 1 if the ruler is on the current hex
35-38 the ruler's special items, bits 1/2/4/8 of design field 9 (writable: 0/1)
40 men on the current hex  41 hits on the current hex (both from HexContents, 76F8h)  42 last battle score  43-45 per side caution / radius / VP weight
46 per side war chest  9 = |world map layer 3| at the current hex (22D0h/22D2h); writing kind 9 sets it (see WORLD_MAP.md)

## Opcodes
 0 n   PRINT next n text lines (confirmed)
 1 n   CHRONICLE: n lines go to the "~:" history log (likely)
 2 n   MENU: n lines "skip,label"; chosen label's skip is applied (confirmed shape)
 3 n   SWITCH on A+B: n plain lines "skip,limit"; first limit >= value wins (confirmed)
 4 n   SKIP n lines IF A > B (or unconditionally if A is absent) (confirmed)
 5     CHAIN: IF A > B (or A absent), run the script named on the next line instead (9C07h; unused)
 6     PICTURE: next line names a graphic, e.g. "magic" (likely)
 7/8   draw an icon at x,y via the WINDOW user library (likely)
10     B := A   (confirmed)
11     B += A   (likely)
12     B changes by A percent (likely)
13     B := 1000 x A (830Ah); the scripts use it for war chests (kind 46)
28 n  the end of the game: the ruler's men := n (0 wounds, -1 pox, -2 assassin), then the
      GAME OVER screen (7B9Fh -> 9D0Bh)
20-29  battles: see BATTLES.md (confirmed, ARAGON 7D91h)
-1     END (confirmed)

Check: GENERIC's "low morale" event fires from `SWITCH on Morale + Loyalty`
with limit 99, which matches its text ("Low morale in $ has caused...").
