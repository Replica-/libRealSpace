# MISN-6D: the remake against GOG's original (2026-12-14, in progress)

Same method as `MISN-6A.md`. Original: `fight_log.py 30 150 out/m6d/fight1.txt`, `M3C_EARLY=1 m3c_watch.py 200 3
out/m6d/orig1.txt` (the Sentry and the F-16Rs are unnamed there: 89B6, 8CBC, 90EA). Remake: autotest `m6d.txt`,
`m6d_a.out` / `.log`.

## Agrees

- The first autopilot press stops in the scene on the way (the Sentry and two F-16Rs; remake jump to (85760, 2148,
  14880), original (89635, 2171, 14116) at the first sample).
- Spawn: the remake places them 10 km ahead and 6 km up (`PLACE ... offset (+-2000 5900 -10000)`); the original's
  first seen at 6.5-8.4 km, 6.8-7.4 km high. The Sentry (90EA) navigates at 150 m/s; both F-16Rs dive at the player
  head-on (07h pursuit, to 330-355 m/s) and pass within 1.5-2 km.

## Differs (one original run)

| | Original | Remake |
|---|---|---|
| After the pass | 8CBC: climb-out (0Eh), a short pursuit, then zoom climbs (04h) from 6.9 km on, away to 18 km, then navigates with no target; 89B6: climb-out, pursuit, attack (16h) at 3.5-4.2 km, turns on Billy after his Immelmann | both pursue (7) and curve in behind the player (aspect 130-175); #6 two short climb-outs (14) |
| Launches | locks: player 162.7 and 168.4 s, Billy 170.3 and 177.0 s (only four attempts in the window) | F-16R#6 from 2.2 km twice, #5 from 6.6 and 6.5 km |
| Player | one hit at 180.2 s, alive at the window's end (about 235 s) | hit twice (FUSELAGE 46 + COCKPIT 43, then 70 + 33), killed at 124 s |

The remake's choice (`SCAIBrain::gogChoose`, scores in the log as type:total): total = score + MVRS weight + a
random +-1. The pursuit's score is 5, so it totals 4 or 6. The zoom climb (1797:020e) needs the target behind
(|bearing| > 89) and scores 1 (aspect < 155) or 3, +4 below the level's floor, +2 below 1000 m above ground, +3
right after another zoom climb (9 if that one is below 1000 m). So a first zoom climb wins only with a height bonus,
and then repeats. The remake's F-16R#5 after the pass: zoom totals 0-2 at 1130-2150 m above ground. Not settled:
whether the original's 8CBC was below 1000 m above ground at its choice (its altitude was 3208 m), and whether the
zoom-away recurs in other original flights.
