# Sword of Aragon: sound

The original only has the PC speaker, and uses it sparingly.

| what | where | how |
|---|---|---|
| CHIRP | WINDOW 0000:0758h; ARAGON 2, HEXWAR 8, SWORD 1 calls | `SOUND 5000, 1: SOUND 2000, 1: SOUND 32767, 1` (a tick is 1/18.2 s; 32767 is a rest) |
| ERRBEEP | WINDOW 0000:07B2h; 9 calls in all | `SOUND 1000, 2` |
| (a low buzz) | WINDOW 0000:07E2h | `SOUND 100, 2` |
| title fanfare | SWORD 57FEh | `PLAY "T120 L8 O2"` then `PLAY "e16e16e c#<a f#e f#a>c#e1"` |
| credits phrase | SWORD 5981h | `PLAY "e16e16eeeea1"` |

All of them are skipped when SoundOn (2A08h) is 0, which the command line's `V` sets.
The durations 1 and 2 are the library's constants at DS:1D76h and 1D7Ah (its data
starts at image offset 84B0h, constants placed by a fix-up record at 7850h).

## In the port
`src/sound.c` renders SOUND and QuickBASIC's PLAY language as square waves
(`soa_sound_render`, `soa_play_render`). The tunes are read from SWORD.EXE at run time
(`soa_title_tune`), not copied into the port. The front end plays the fanfare under the
title, chirps at the start of your battle turns, and gives the error beep when an
order can't be carried out. The platform takes samples through `fe_platform.audio`
(SDL2: a 22050 Hz mono queue); GAME menu > Sound Off/On.
