# MISN-7A: the remake against GOG's original (2026-12-14, done: agrees)

Same method as `MISN-6A.md`. Original: `fight_log.py 30 150 out/m7a/fight1.txt`, `M3C_EARLY=1 m3c_watch.py 200 3
out/m7a/orig1.txt` (the SURF2s fly the F-15 model and show as F-15xxxx). Remake: autotest `m7a.txt`, `m7a_a.out`.

- The first autopilot press stops in the scene on the way: original (69377, 2655, 94995) at the first sample, remake
  (69697, 2704, 94991). The remake places SURF2#1 / #2 9-10 km to the left, 1-1.2 km up; the original's are first
  seen 7-8 km off in pursuit / attack (07h / 16h).
- Launches at the player: original 104.1, 109.8, 115.5 s (5.7 s apart), then Billy at 122.1 s; remake four from
  5.4, 5.1, 4.9 and 4.7 km, about 5.5 s apart.
- The original's player is killed by the first missile (14.4 s after launch); the remake's survives the first hit
  (38 + 28) and is killed at the third (105 s).
