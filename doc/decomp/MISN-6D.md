# MISN-6D: the remake against GOG's original (2026-12-14, done)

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

## Fixed: the F-16Rs pulled out of the dive too high

Two more original flights (`out/m6d/orig2.txt`, `orig3.txt`) and the terrain under the original's positions (the new
autotest command `groundat X,Z;X,Z...`, the same terrain in both games):
- all three: 89B6 dives to about 2400 m (about 300 m above ground; 325 m in run 1), then alternates climb-outs (0Eh)
  and attacks (16h); 8CBC climbs out at 590-930 m above ground and zoom-climbs two or three times (run 1: on and
  away to 18 km), then pursues and attacks again (runs 2, 3);
- the remake's pair levelled off at 1000-1400 m above ground with the player at 200-300 m, and #5 never climbed out.
The cause was `guidanceSolution`'s corrections (the listing's build): a 200 m deck and a dive limit keeping a
half-max-g pull-out radius (v^2 / (9.8 n / 2), 2.5 km at 330 m/s and 9 g) above it. GOG's pursuit (167c:0779) copies
the line of sight 4E1D to 4E6B as it is, and the attack aims the same way; the stick controller steers to it with no
floor; the climb-out is chosen at the next maneuver choice (score 10 at or below the level's floor while diving).
`SCPilot::CmdGogSteer` now hands the GOG pursuit and attack ticks to the controller directly. Remake after the fix
(`m6d_b.out`): #5 climbs out at 978 / 454 m, zoom-climbs at 621 / 921 / 1350 m and then pursues from 9-16 km; #6
dives to 54 m, then climb-out / pursuit / attack at 4.4-4.9 km. The player is killed by #6's two missiles at 127 s.
