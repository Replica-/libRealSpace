# MISN-8C: the remake against GOG's original (2026-12-15, done: agrees as far as hands-off goes)

Same keys as `MISN-8B.md`. Original: `M3C_EARLY=1 M3C_RESCAN=6 m3c_watch.py 200 3 out/m8c/orig1.txt`. Remake: autotest
`m8c.txt` (= `m8a.txt`), `m8c_a.out`, `m8c_autotest.log`; terrain along the line with autotest `groundat`
(`gnd8c.txt`).

## The mission

Grand Canyon. The player (F-16) alone; the cast has an F-18 pair and an A-10 pair. Areas: Strike Base, Depot,
Insertion; nav points take off, check point one, check point two, bomb base, return home.

## Agrees

- The first autopilot press jumps straight onto the nav point at (54000, 1500, -37000), heading west: original
  (53497, 1509, -37000) at the first sample after it, remake (53880, 1502, -37001). The later presses do nothing in
  either game. The nav point's scene (zone 2) has no cast member placed on activation in the remake, and no
  aircraft but the player appears in the original's scans.
- The hands-off player then climbs slowly west down the canyon and flies into its wall: original last seen at
  (44323, 1804) 64 game s after the jump's sample, gone 2.6 s later; remake at (44068, 1823), over the 1825 m step
  at x 44000 by a few metres, then into the next rise (1923 m at x 42400) at 89 s. The climbs differ by about 10 m
  at the wall, so which step ends the flight is a coin toss.

## Not compared

The F-18 and A-10 pairs never meet the hands-off player in either game; comparing them needs a flight that clears
the canyon wall (and probably the depot's destruction, if that is what brings them).
