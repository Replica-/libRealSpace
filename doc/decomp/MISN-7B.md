# MISN-7B: the remake against GOG's original (2026-12-14, done: agrees)

Same method as `MISN-6A.md`. Original: `fight_log.py 30 150 out/m7b/fight1.txt`, `M3C_EARLY=1 m3c_watch.py 200 3
out/m7b/orig1.txt`. Remake: autotest `m7b.txt`, `m7b_a.out`.

- The first autopilot press stops in the nav point's scene (GOGOONA / GOGOON): original (100239, 4839, 96407) at the
  first sample, remake (100534, 4864, 96651); the remake places the Goons 10-11 km to the right.
- One lock and launch at the player in both (remake from 2734 m); the first missile kills the player (original
  7.5 s after the launch, its attack object already freed when the log was read, so unnamed; remake at 93 s).
