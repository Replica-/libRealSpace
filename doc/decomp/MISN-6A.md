# MISN-6A: the remake against GOG's original (2026-12-14, done: agrees)

Same method as `MISN-5C.md`, hands-off after the keys of `m3c_watch.py` (throttle, pull, gear, autopilot at 40 s and
every 15 s). Original: `fight_log.py 30 110 out/m6a/fight1.txt` and `out/m6a/fight2.txt` (the second with every
launch attempt). Remake: autotest `m6a.txt` (= `m5c.txt`), `out/.../debugger/Release/m6a_a.out`.

## The mission

The player (F-16) and Billy; the first autopilot press stops in a zone-3 scene of two F-15s (the remake's jump lands
at (-63814, 29832)). After the player's loss Billy fights three F-15s (remake: shot down at 327 s; not compared, the
original's flight ends with the player).

## The F-15's missile attack (agrees)

| | Original (fight2) | Remake |
|---|---|---|
| Launches | 98.4 s and 111.7 s (13.4 s apart); 88 attempts, the seeker locked twice | from 7.6, 7.0 and 6.5 km, 13.5 s apart |
| First missile | hits after 15.4 s (three hit calls), the player survives | hits after 15.3 s: FUSELAGE 34, blast COCKPIT 26 |
| Second missile | hits after 13.6 s, the kill handler runs | hits after 15.3 s: FUSELAGE 38, blast COCKPIT 32, killed |

The launch breakpoint (167c:0c0d) is only reached when the code jumps there, so fight1 and fight2 show one launch
where the seeker locked twice; the attempts' log (3922:10fe's return at 167c:0c01, AX = the target) counts them.
Billy (fight2) tried 182 times in the window without a lock.
