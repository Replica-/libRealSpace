# MISN-10A: the remake against GOG's original (2026-12-16, done: agrees)

First of the 10x/11x missions that were never compared (GAPS 52). Same method as `MISN-8X.md`, keys of
`m3c_watch.py` (throttle, pull, gear, autopilot at 40, 55, 70, 85 s). Original (own DOSBox-X, `DBX_WORK =
out\dosbox_x4`, ports 5605 / 5606): run 1 `M3C_EARLY=1 M3C_RESCAN=4 m3c_watch.py 400 3 out/m10a/orig1.txt` (to game
188 s), run 2 `fight_log.py 30 260 out/m10a/fight1.txt` from the start. Remake: autotest `m10a.txt` (= `m8x.txt`),
`m10a_a.out`, `autotest_m10a.log`.

## The mission

Strike Base (-129000, 147000), then Nav 1 (-90000, 45000), Base 1, Nav 2 and Base 2; "Destroy base" twice. Four
F-18 pairs (team 255) wait at Nav 1 (area 2) and around the bases. The player (F-16DES) and Billy.

## Agrees

- First press: both stop in the Nav 1 scene, original (-94779, 3809, -57087) about 2 s after the landing, remake
  (-95335, 3811, -58670) at the landing. The later presses do nothing in both (enemies near).
- The Nav 1 F-18 pair is placed at 6.3 and 3.8 km in both and pursues the player (original 07h, remake maneuver 7),
  alternating with attacks (16h / 22); both close to 400-900 m behind the hands-off player and fire Sidewinders and
  guns. Billy breaks on them (remake at 65 s, original attacks 8F46 by game 27 s).
- The pair's end, original run 1: at game 162.9 s the two F-18s are 28 m apart while 90E6 does a split-S away from
  Billy's attack; at the next sample (165.8 s) 8F46 is gone and 90E6 falls with no maneuver, flag 1 counts 1 then 2
  (182-185 s). Remake: `COLLISION: F-18A#1 and F-18#2` at 169 s while F-18#2 evades Billy's Sidewinder; both
  destroyed. The same collision of the pair in both games.

## Varies run to run (original)

- Run 2: Billy's two launch attempts at F-18 8F7C find a seeker but never launch; the F-18s fire three Sidewinders
  (one hits the player, three hit-handler calls at once) and gun the player about eight times; Billy's gun kills
  8F7C, which then hits the ground; the damaged player hits the ground and dies. The remake's player takes two
  gun hits (FUSELAGE 14 each, 160 and 164 s) and lives.
