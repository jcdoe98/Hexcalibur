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
- **The group AI** (HexOrders 3B9Bh-4113h, AIGoal 468Fh, AIMoveGroup 4918h, AIStep
  4D22h) is still the port's approximation; FindTarget (369Bh) and Destination (391Eh)
  now follow the original. ThreatEstimate (B03Bh) is not ported (threat 0).
- **Hand placement** of your units (1E9Dh: "Select position of", Random placement, Delay
  until next turn) is only partly in the front end.

## World (ARAGON)
- **Information menu** (Weather, Player, Chronicle, City summary; ARAGON 0B12h-1543h) is
  not in the front end yet. The chronicle is now kept and saved (.HI).
