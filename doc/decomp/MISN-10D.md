# MISN-10D: the remake against GOG's original (2026-12-16, done: agrees)

GAPS 52 / 57. Same method as `MISN-10A.md`. Original (own DOSBox-X, `out\dosbox_x4`): `M3C_EARLY=1 M3C_RESCAN=6
m3c_watch.py 330 4 out/m10d/orig1.txt` (to game 285 s). Remake: autotest `m10d.txt` (= `m8x.txt`), `m10d_a.out`,
`autotest_m10d.log`.

## The mission

"Intercept IRS jet": one area, Intercept (80000, 28000, radius 40 km), with a 747 (THE747) and eight F-15 escorts
(IRSGOONA / IRSGOONR, F15LOADA) 7.3-7.7 km out. The player (F-16DES) and Billy (AIRLOADM).

## Agrees

- First press: both stop in the intercept scene, original (48340, 10799, -45524), remake jump to (46160, 10702,
  -46948). Only the first escort pair is placed (remake `PLACE IRSGOONA#3 / IRSGOONR#4`, original 9048 / 91B2) about
  7 km away and slow at first (original 73-220 m/s); the 747 is not met in either run.
- Both pairs pursue (07h / 7) and close in a long tail chase: original 91B2 to 1.5 km at game 59 s, then 4-8 km,
  then steadily in to 0.3-0.7 km by game 211-280 s; remake to 2.0-2.4 km at 71 s, out to 8 km, back to 2.2 km by
  179 s.

## Differences seen, not chased

- The remake's leader fires a Sidewinder from 2.7 km at about 180 s (it misses), the pair drops back to 10-12 km and
  closes again, and a Sidewinder kills the player at 363 s (FUSELAGE 38, blast COCKPIT 19). The original's player
  still flew at game 285 s with the pair 290-1450 m behind. One run each; launches and hits vary.
