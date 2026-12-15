# MISN-11X: the remake against GOG's original (2026-12-16, done: agrees)

MISN-11X replaces MISN-11B at gameflow node 37 (`32:32 12:33 6:73 30:0 12:46`: MLST 33 = 11B or MLST 46 = 11X).
GAPS 52 / 60. Same method as `MISN-10A.md`. Original (own DOSBox-X, `out\dosbox_x4`): `M3C_EARLY=1 M3C_RESCAN=6
m3c_watch.py 330 4 out/m11x/orig1.txt` (to game 196 s). Remake: autotest `m11x.txt` (= `m8x.txt`), `m11x_a.out`,
`autotest_m11x.log`.

## The mission

"Bomb depot": 11B's map with NAV 1 (the Muster point, 60000, -40000), NAV 2, an Enemy Base and a ".Bad Place to Be"
box ("Avoid disputed territory"). SURFDUDE joins at NAV 1; F-18 pairs on the way.

## Agrees

- First press: both stop at NAV 1, original (60027, 3996, 39925), remake (60097, 3991, 39726); SURFDUDE joins.
- Second press: both stop in a scene with an F-18 pair 13.4-13.9 km out (original 9246 / 90DC, remake PUNKA#1 /
  PUNK#2, placement speed 140), the player near (51634, 4101, 115210) at game 55 s in the original and (51957,
  4100, 111416) in the remake. The pair flies straight at height 2645 and 95 m/s (remake 194 kt), passes 7.4 km
  (original) / 5.4 km (remake) from the player at its closest and never engages.
- SURFDUDE holds 1.1-1.6 km behind the hands-off player in both.
