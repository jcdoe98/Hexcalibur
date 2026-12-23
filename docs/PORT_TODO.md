# Port: known gaps against the original

Found while hand-cleaning the decompile (`decomp/clean/`). Fixed items are in the git log;
this file lists what is still open.

## Battles (HEXWAR)
- **Fog of war display.** Spotting is ported (Recovery's pass at each side's start,
  looking around after each step, melee and hits showing stacks, Teleport). The front
  end hides enemy stacks no one on your side has spotted. Whether the original also
  drew your *own* unspotted stacks hidden is up to the WINDOW library's drawing, which
  isn't traced; the port always shows them. The old range shading is kept as a guide.
- **Picking a computer group** (346Eh) weighs units by hits²/full hits against the
  stacking limit (200) and takes only a contiguous run of the same pace; the port uses
  stacking points and skips over units of another pace.
- **The group AI.** Now as the original: FindTarget (369Bh), Destination (391Eh), the
  caution formula (46F6h), monsters looting and killing (4D22h, 4F66h). Still the port's
  own: the order of the remaining choices before moving (supply first, entrench when threatened, cast
  or fire within Reach, force-march when stamina allows; ComputerOrders in
  `decomp/clean/HEXWAR/ai_orders.bas`), the break-and-run check, and ThreatEstimate
  (B03Bh, now ported). Movement (MoveUnits 5159h) now follows the original: step by
  step with wobble and barred directions, re-targeting, running (and leaving the map),
  stepping into an enemy hex to attack, the attack strength from the moves left, the
  threat check per step (ThreatEstimate B03Bh).

## World (ARAGON)

## Tutorial: beginner missions (user's plan, 2026-12-21)
- [x] (2026-12-22) Mission 1, running a city: title "Tutorial"; lessons once per screen; goal: conscript, make a unit, camp
- [x] (2026-12-22) Mission 2, field battle: goblins on HILLBRSH; steps move, fire, hand attack, end turn, win
- [ ] Mission 3, taking a city: attack a defended city (cover, holding the centre for VP, turn limit)
- Steps and text are the user's to write.

## Modern Map (restarted 2026-12-21)
- [x] (2026-12-21) Cities on the modern map: art, original name plate, blue/red outline
- [x] (2026-12-22) Forts, walls: stone bricks and earthworks (sand done 2026-12-22)
- [ ] Some early unit picks (01, 04, 07) keep a thin pink line at the feet
- [ ] Shore pieces (33-44) not drawn; crinkly shores stand in
- [x] (2026-12-22) Unit figures: all 28 classes picked
- [x] (2026-12-22) Terrain value 5 (mountain tops, battle maps only): tex_top, icy spikes, snow
- [x] (2026-12-22) Modern battles: map look, unit figures, side colours and outlines

## Front end, modern mode (2026-12-19)
- [x] (dropped 2026-12-21, modern mode removed) Check on the TV: the move tint (yellow in moves, orange by force march) and enemy
  figures recoloured to their side. Built, never seen on screen.
- [ ] Deployment: a scripted headless run stalled at "Select position of 2nd Javelins".
  Unconfirmed whether that's the script pressing OK on a spot that unit can't take, or a bug.
- [x] (dropped 2026-12-21, modern mode removed) Art: everything in the modern pack is a placeholder (img2img takes, unit take A);
  the description-based route is ~/Projects/Sword-of-Aragon-modern-art/describe.py.
- [ ] Battle event log line instead of popups for small events (scoped, not built).
- [ ] Tutorial: goal card, first-time guides, Rules page from RULES.txt, guides on by
  default (scoped and agreed; text is the user's to write).
- [x] (dropped 2026-12-21, modern mode removed) Stricter gate (optional): check the original files' SHA-256 before loading the pack.
- [ ] Linux build: never compiled with gcc (docs/LINUX.md says untested).

