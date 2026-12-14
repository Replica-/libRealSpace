# MISN-6B: the remake against GOG's original (2026-12-14, done: agrees)

Same method as `MISN-6A.md`. Original: `fight_log.py 30 150 out/m6b/fight1.txt` (no launch attempt, no hit),
`M3C_EARLY=1 m3c_watch.py 120 3 out/m6b/orig1.txt`. Remake: autotest `m6b.txt` (= `m5c.txt`), `m6b_a.out` / `.log`.

- The first autopilot press stops in the nav point's scene (11 cast, the A-10 pair among them); the later presses
  do nothing in both. Remake landing (-123540, 4339, -47436); the original's first sample after the jump
  (-123389, 4349, -48333), at 202 m/s and 3 s samples.
- The A-10s (two unnamed objects 8C42 / 8DAC in the original, 200 m apart) start their take-off roll as the player
  comes north. At the same player position (z about -51 500 / -52 700): original -64 182 / -63 826 at 56 / 55 m/s,
  remake -63 995 / -63 746 at 55 / 56 m/s, climbing slowly at 2525-2700 m.
- The remake's A-10s then chase the player and Billy with no weapon selected (maneuvers 15, 14, 7, 4); the
  original's tries no launch in 150 s.
