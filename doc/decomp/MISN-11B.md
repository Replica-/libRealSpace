# MISN-11B: the remake against GOG's original (2026-12-16, done: agrees)

GAPS 52 / 59. Same method as `MISN-10A.md`. Original (own DOSBox-X, `out\dosbox_x4`): `M3C_EARLY=1 M3C_RESCAN=6
m3c_watch.py 330 4 out/m11b/orig1.txt` (to game 233 s). Remake: autotest `m11b.txt` (= `m8x.txt`), `m11b_a.out`,
`autotest_m11b.log`.

## The mission

"Bomb base & runway": Strike Base (74000, 4000), Muster (60000, -40000), L.A. Base (148000, -150000), NAV 2,
Approach and an Air Patrol box with the Sentry and two F-15s (team 1). F-18 pairs (PUNK / PUNKA / PUNKR) in areas 2,
4 and 5. An F-15 wingman (SURFDUDE) waits at the Muster ("Join wing").

## Agrees, closely

- First press: both stop at the Muster, original (60064, 3994, 39823), remake (60097, 3991, 39726); SURFDUDE is
  placed there and joins (original 97D8 pursuit 07h on the player, form 1; remake within 0.4-1.0 km).
- Second press: both stop in the area-5 scene with its F-18 pair, original about (20835, 3238, 94701), remake jump
  to (21515, 3313, 94120). The pair (placement speed 140) comes within 1-2 km, then flies off in a straight line at
  height 2645 and 94.7 m/s in the original (93F6, navigate 15h) and at height 2645 and 194 kt (= 99.8 m/s; actsum
  prints knots) in the remake, never engaging.
- SURFDUDE then holds about 1.04 km behind the hands-off player for the rest of both runs (original 1042-1055 m,
  remake 1.0 km), the player climbing slowly on the same line.
