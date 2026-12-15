# MISN-1B: the remake against GOG's original (2026-12-15, GAPS item 47: Stern's flight after his bombs fixed)

"Mission Two -- Bombing Rebel Depot", Mauritania. The player (F-16) and Stern (F-16, BMBLOADL) take off from the
base (area 0), fly nav 1 (area 2) and nav 2 (area 3, scene with a Mirage pair placed (-10000, 1000, 0) and
(-11000, 1200, 500) from the player) to the depot (area 1: radar RDRSTL2, four 40MMAA guns, two HANGB22, DRUMD24,
MILC20). Flag 2 counts the depot's damage (hangar or drums +2, MILC20 +3, radar +2 and the guns' AI off); 10 wins.

Keys as `MISN-8B.md` (throttle, pull, gear, autopilot at 40, 55, 70, 85 s). Original (DOSBox-X, default ports):
`M3C_EARLY=1 m3c_watch.py 400 3 out/m1b/orig1.txt`; state `misn1b_air` (`fly_save.py 38`, after the gear, before
the first autopilot); from it, the player moved to (20000, 6000, -150000) by `sam8a/place.py` and held there with
`hold_track.py 130 1 ... 8CB2 8E72` (`out/m1b/hold_orig.txt`); state `misn1b_pass` (held 56 s, then released) and
`player_hits.py misn1b_pass 45 1 out/m1b/hits_pass.txt`. Remake: autotest `m1b.txt` (= `m8a.txt`), `m1b_a.out`
(before the fix) / `m1b_b.out`; `m1b_hold.txt` (`placeat` every 60 frames), `m1b_pass.txt` (released at frame 5760).

## Agrees

- The two autopilot presses: nav 1, then about 14 km short of the depot (original (47344, -116081), remake
  (44213, -115060)); the third and fourth presses do nothing (the depot is the next point). The hands-off player then
  flies the same climbing line on heading 72-73 (original 6979 m at x 61 km, remake 7014 m at x 60 km).
- Stern bombs the depot in passes ("Hawk: Target ahead. I want precision bombing."): original flag 2 = 2 from game
  100 s (a hangar or the drums); the remake's fixed run destroyed hangar #9 (+2), the earlier run the MILC20 (+3).
- The Mirages never appear in the hands-off flight in either game (the autopilot skips nav 2, so their scene never
  starts).
- Placed at nav 2 and held: the Mirages spawn about 11 km east (original (31085, 6739, -151067) / (30085, 6840,
  -150539), remake (31000, 6308, -151259) / (30000, 6595, -150804)); both slow down for about 16 s, then close on the
  same line and pass the held player at game 73 s (original) / 75-79 s (remake): original 10.0 km at 32 s, 4.9 km at
  57 s; remake 8.4 km at 40 s, 4.9 km at 57 s. The remake's Mirages gun the held player head-on from 1.2-1.3 km.
  The spawn heights differ by the player's pitch (the offset turns with it: original 33 deg, 1000 cos 33 = 839 =
  its +840 m; remake 54 deg after the take-off pull), not by the placement.

## Fixed: Stern after his last bomb (GAPS item 47)

After his last bomb run the remake's Stern (order done, goals 5 2 4 3) froze at heading 94.9, throttle 30, and
descended straight through the ground to -12 km. GOAL 4 (`gogCombat`) cancelled every behaviour and the autopilot on
each call before finding no air target; GOAL 3 (the wander) then restarted its navigation segment, so nothing ever
steered. GOG's selector 1521:0d92 ticks a running maneuver (pilot+0D, the navigate 15h included) and returns 1; only
the engage reaction (1b55:0341) cancels a nav maneuver first. The original's Stern switches to `15h navigate` and
flies level at 5675 m, 235 m/s. Now `gogCombat` ticks a running behaviour; the remake's Stern flies level wander legs
at 4.9-5.8 km.

## Not comparable

- The placed player released from the hold: the original's climbs at about 34 deg and accelerates (225 -> 246),
  outrunning the Mirages (closest 3.8 km, no hit); the remake's, at 54 deg, slows and is caught (0.6 km). The take-off
  pull leaves a different pitch (the keys were made for the autopilot press at 40 s), so free flight after a
  placement is not a test of the Mirages.
