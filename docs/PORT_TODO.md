# Port: known gaps against the original

Found while hand-cleaning the decompile (`decomp/clean/`). Fixed items are in the git log;
this file lists what is still open.

## Battles (HEXWAR)
- **Fog of war.** Recovery (2ACFh) runs a spotting pass (BFF8h, written out in
  `decomp/clean/HEXWAR/turn.bas`): a stack nobody hostile can see is stored as a negative
  HEX() entry and drawn hidden. The port shows every unit.
- **Picking a computer group** (346Eh) weighs units by hits²/full hits against the
  stacking limit (200) and takes only a contiguous run of the same pace; the port uses
  stacking points and skips over units of another pace.
- **Melee aftermath** (AA1Eh-AFFFh: holding, falling back, taking the hex) is still
  the port's reading from COMBAT.md; the blows themselves (9A9Ah-AA1Dh) now follow the
  code.
- **The group AI.** Now as the original: FindTarget (369Bh), Destination (391Eh), the
  caution formula (46F6h), monsters looting and killing (4D22h, 4F66h). Still the port's
  own: the order of the remaining choices before moving (supply first, entrench when threatened, cast
  or fire within Reach, force-march when stamina allows; ComputerOrders in
  `decomp/clean/HEXWAR/ai_orders.bas`), the break-and-run check, and ThreatEstimate
  (B03Bh, now ported). Movement (MoveUnits 5159h) now follows the original: step by
  step with wobble and barred directions, re-targeting, running (and leaving the map),
  stepping into an enemy hex to attack, the attack strength from the moves left, the
  threat check per step (ThreatEstimate B03Bh, with cover approximated by elevation).
- **Shared hexes.** In the original an attacker moves *into* the enemy hex, under the
  enemy's units, and the fight happens there; the port keeps the attacker next door.
- **Hand placement** of your units (1E9Dh: "Select position of", Random placement, Delay
  until next turn) is only partly in the front end.

## World (ARAGON)
- **Information menu** (Weather, Player, Chronicle, City summary; ARAGON 0B12h-1543h) is
  not in the front end yet. The chronicle is now kept and saved (.HI).
