# MISN-10B: the remake against GOG's original (2026-12-16, done: agrees)

GAPS 52 / 54. Same method as `MISN-10A.md`. Original (own DOSBox-X, `out\dosbox_x4`, ports 5605 / 5606):
`M3C_EARLY=1 M3C_RESCAN=4 m3c_watch.py 400 3 out/m10b/orig1.txt` (to game 285 s). Remake: autotest `m10b.txt`
(= `m8x.txt`), `m10b_a.out`, `autotest_m10b.log`.

## The mission

Strike Base, Nav 1 (6000, -29000), an unnamed area (12000, -85000), Target One (24000, -136000) and Target Two
(112000, -92000), each target a ship group (BOATX x2 and a DESTROYS site with SA-6s). One F-18 pair (F18LOADA) waits
in area 2 and is met on the way. The player (F-16DES) and Billy (MAVLOADM). MISN-10X is the alternate with three
pairs (`MISN-10X.md`).

## Agrees

- First press: both reach Nav 1, original (6025, 2331, 29407 in the scripts' axes), remake (6080, 2316, 29100).
- Second press: both stop in a scene "on the way" with the F-18 pair: original player at game 38 s about (12100,
  2080, 62150), remake jump to (12062, 2104, 60118). The pair is placed 2.2-2.9 km away in both, slow at first
  (placement speed 160: original 70-150 m/s with a split-S and slow recoveries 0Fh, remake 178-263 kt).
- Over the next 200 s one F-18 settles 300-500 m behind the hands-off player in both (original leader 9126 by game
  214 s, remake F-18R by 229 s) while the other trails 2-14 km.

## Differences seen, not chased

- Which F-18 closes (original the leader, remake the wingman) and so Billy's geometry: the original's Billy pursues
  the trailing wingman 8F66 4-15 km from the player. The remake's Billy, attacked from 594 m by F-18A, does a
  split-S and then a chain of zoom climbs (maneuver 4, scored 7 against the pursuit's 4-5) away from F-18R, which
  sits behind him flying the other way; he ends 28 km out at 7 km height. The zoom score is GOG's 1797:020e as ported
  (a zoom after a zoom above 1000 m gets +3, a target pointing away +3; checked again in the listing this day), and
  each zoom is GOG's 2.0 s (167c:1003 / 103f), so the chain follows from the geometry.
- Outcome: the remake's player takes six gun hits at 286 s (FUSELAGE / TAIL, 14 each) and more later; the
  original's run ended at game 285 s with the leader 315 m behind and no hit logged by the watch (it does not log
  hits).
