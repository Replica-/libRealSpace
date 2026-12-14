# MISN-7C: the remake against GOG's original (2026-12-14, done)

Same method as `MISN-6A.md`. Original: `fight_log.py 30 150 out/m7c/fight1.txt`, `M3C_EARLY=1 m3c_watch.py 200 3
out/m7c/orig1.txt`. Remake: autotest `m7c.txt`, `m7c_a.out` (before the fix), `m7c_b.out` / `m7c_c.out` (after).

## Agrees

- The first autopilot press stops in the scene on the way (GOGOONA / GOGOON and a 40 mm gun far off): original
  (69549, 2672, 99472) at the first sample, remake (69784, 2722, 99317).
- The original's Goon (F-15CF96) locks the player once and its missile hits 5.5 s later; the player survives and is
  hit again from 147 s on (alive at about 235 s). The remake's GOGOONA guns the player (two RWING hits) and its
  missile from 1.5 km hits (FUSELAGE 38, COCKPIT 30).
- The original's hands-off player climbs steadily after the jump (2672 -> 3782 m); the remake's too until the first
  gun hit (149.6 s, 3626 m), then dives into the ground: the round destroyed RWING (14 against 5), which halves
  the lift. GOG does the same: flight +7Eh (5401:16a2..16f0) = (LWING max + RWING max - their damage) / (their
  max), set from the damage record (+05h / +06h the maxima, +1Ch / +1Dh the damage), and the lift (5401:0286) is
  [+66h] x [+7Eh] x alpha x q.

## Fixed: a gun hit on a runway extension 280 km away

The remake's first run had "Cujo: Trespasser eliminated." at 78.8 s, before any hit on the player: `GUN HIT NULL`
while GOGOONA gunned the player. The target was NULL#12, a friendly runway extension (RWYEXT18) at (-25559, 357,
-155355). Its shape has no vertices, so `RSEntity::CalcBoundingBox` left min = FLT_MAX and max = FLT_MIN: the radius
(FLT_MAX) made it a big object, tested everywhere (as GOG does for big objects), and the inverted slabs held every
segment on the box's negative side. The box of a shape with no vertices or triangles is now zero at the centre;
max starts at -FLT_MAX (FLT_MIN, the smallest positive float, held a max of 0 on an axis whose vertices are all
negative). The HIT log lines now give the game time.
