# MISN-6C: the remake against GOG's original (2026-12-14, done: agrees)

Same method as `MISN-6A.md`. Original: `fight_log.py 30 150 out/m6c/fight1.txt`, `M3C_EARLY=1 m3c_watch.py 100 2
out/m6c/orig1.txt`, `player_hits.py misn6c_f18 80 2 out/m6c/hits1.txt` (state `misn6c_f18`: `fly_save.py 46`; saved at
44 s, 4 s after the jump, the game hung on load, as `misn5c_mirages` at 57 s). Remake: autotest `m6c.txt`, `m6c_a.out`.

- The first autopilot press stops in the nav point's scene of two F-18s (remake landing (-130753, 2617, 130532),
  original (-130688, 2610, 131182) at the first sample after the jump).
- Spawn: the remake places them 5 km west of the player heading 87 (`PLACE ... offset (5000 200 -2000) azimuth
  270`); the original's first seen 13 s later (the scan's range), heading 87 at 232 m/s, which back-projects to within
  about 650 m of the remake's spot.
- The leader goes into its attack (16h = 22) at 2277 m (original, game 34.4 s) / 2164 m (remake), behind and to the
  side, and launches.
- Outcome, original: fight1 two launches 13.6 s apart, the first missed, the second hit (three hit calls and its
  blast) without a kill, more hits later, alive at the window's end; hits1 the first missile's direct COCKPIT hit
  (amount 35348) took the pilot slot and the kill handler ran. Remake: the first missile hits FUSELAGE 46 and its
  blast COCKPIT 40, killed.
