# MISN-10X: the remake against GOG's original (2026-12-16, done: agrees)

MISN-10X replaces MISN-10B at gameflow node 33 (`10:213 12:29 30:0 12:45`: MLST 29 = 10B when flag 213 is set,
else MLST 45 = 10X). GAPS 52 / 55. Same areas and messages as `MISN-10B.md`; on top of 10B's F-18 pair it has a
second F-18 pair (area 2, offset (0, 0, 3000)) and an F-16GRAY pair placed later (-3800, 3800). Original (own
DOSBox-X, `out\dosbox_x4`): run 1 ended at the first autopilot on a debugger timeout (`BREAK` during the fly-by);
run 2 `M3C_EARLY=1 M3C_RESCAN=6 m3c_watch.py 300 4 out/m10x/orig2.txt` (to game 234 s). Remake: autotest `m10x.txt`
(= `m8x.txt`), `m10x_a.out`, `autotest_m10x.log`.

## Agrees

- The two presses as in 10B: Nav 1 (original (6581, 2334, 29744), remake (6000, 2315, 29000)), then the scene on
  the way (original about (11975, 2052, 61091) at game 42 s, remake jump to (12062, 2104, 60118)).
- Only the first F-18 pair is placed there, in both: 3.5 km (original) / 2.9 km (remake), slow at first
  (original 76-156 m/s with attacks and slow recoveries; remake placement speed 160). The second F-18 pair and the
  F-16 pair are not met at that point in either game (the remake places the F-16 pair later, at (21754, 97344)).
- Billy pursues the leader (original air 9126, remake engages F-18) and both F-18s close behind the player.

## Differences seen, not chased

- Outcome: the remake's player dies at 90 s to an F-18 Sidewinder (FUSELAGE 38, blast COCKPIT 38); the original's
  hands-off player still flies at game 234 s with both F-18s 570-950 m behind (the watch does not log hits). One
  run each; AI missile hits vary run to run (`MISN-6X.md`, `MISN-8X.md`).
