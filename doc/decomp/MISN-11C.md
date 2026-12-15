# MISN-11C: the remake against GOG's original (2026-12-16, done: agrees)

GAPS 52 / 61. Same method as `MISN-10A.md`. Original (own DOSBox-X, `out\dosbox_x4`): `M3C_EARLY=1 M3C_RESCAN=6
m3c_watch.py 330 4 out/m11c/orig1.txt` (to game 169 s and on). Remake: autotest `m11c.txt` (= `m8x.txt`),
`m11c_a.out`, `autotest_m11c.log`.

## The mission

"Destroy carrier": Strike Base (74000, 4000) and the Carrier box (-90000, -130000) with the carrier group (CV,
destroyers) and F-18s (PUNK) on deck. The player (F-16DES) and Billy.

## Agrees, closely

- First press: both stop in the carrier's scene at about 9.1 km height, original (-70061, 9098, 114204), remake jump
  to (-70314, 9106, 114278) (scene of 10 cast: CV, two PUNKs, destroyers).
- The F-18 pair climbs out from near sea level 23-26 km away (original 9060 climb-out 0Eh at 478 m, then pursuit
  07h; remake PUNK#12 / #13 from 712 m) and closes on the high player: original 4.0 km at game 91-96 s, remake 3.8 km
  at 105 s. Both then fall back slowly while climbing (slow recovery 0Fh in the original) to 15-17 km (original game
  150-169 s) / 13-17 km (remake 145-185 s).

## Differences seen, not chased

- The remake's pair hits the player with a Sidewinder at 197.5 s (FUSELAGE 34, blast COCKPIT 15; the player lives)
  and guns it later (496-562 s); the original's watch does not log hits and the pair was 16-17 km away when it
  ended.
