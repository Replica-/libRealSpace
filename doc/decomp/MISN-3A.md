# MISN-3A ("Andes Mallorca"): the remake against GOG's original, first look (2026-12-12)

Same method as `MISN-2A.md`.
- **Original:** `scripts/dosbox_x/m2_watch.py` (take-off at full throttle, pull up, gear up, four autopilots, hands
  off; every aircraft and the flags every 5 s), and `maneuver_watch.py MIG2` for the MiG-29s' running maneuver.
- **Remake:** autotest `m2cmp2.txt` (`takeoff`, `noai`, `gear`, four `autopilot`, `actors` and `prog` every 300
  frames to frame 9000).

## The mission

Cast and programs, from `scripts/mission_misn3A.txt` (UTF-16):
- Player (F-16) at Strike Base; mission program 0: take off from WP 1, fly to area 3 ("Patrol"), WP 4, WP 2, land.
- GWEN (#1, F-16, team 1, "Phoenix"), program 7: take off, then FOLLOW the player (order AAh).
- MiG-29s #4 (order A7h) and #5 (FOLLOW #4), spawned relative to the player in area 3.
- Three MiG-21Rs (#24-#26) and the armored column (#6-#22: vehicles on waypoint routes, programs 8-17, two of them
  23 mm guns). Program 4 sets flag 0 when 10 are destroyed.

## What agrees

- After the first autopilot the player is put in the patrol area and the two MiG-29s appear ahead. The later
  autopilots are refused while they live. The flags read `0 0 0 0 66 65` in both games.
- The fight's shape: a head-on pass at about 1.2 km, the MiG-29s turn about (down to 100-150 m/s), then chase at
  about 380 m/s. GOG's pursuit speed rule (167c:06c4) was read and matches the remake's port line for line.
- Nobody shot the hands-off player down in about 200 s in either game.

## What differs (not settled)

- **First original run (`m3_orig1`):** the MiG-29s never came closer than about 2.2 km behind the player and then
  held 3.3 km at the player's speed; Gwen stayed 1.0-2.4 km behind the player and never engaged.
- **Remake run:** MiG-29 #4 closed to about 1.0 km, ran the attack maneuver (gun) at 1.4 km, and latched the
  player's tail threat. Gwen called "Bogey on your tail!" / "I'm on him", engaged (the remake's tail-threat path of
  the follow order), and ended 5.8 km from the player.
- **Second original run:** a MiG-29 did run the attack maneuver (16h) twice (frames 4134 and 4519), then flew with no
  maneuver and dived; it was gone by frame 5822 while the player still lived.

So the original's fight varies from run to run, and one run per game does not show a difference in the AI. Before
calling one, fly several runs in each game. Count, for each run, the closest MiG-to-player distance, the attack
maneuvers, and when Gwen engages.

## Tools changed

- `maneuver_watch.py`: a non-empty NAME is a prefix (object names end in their DS address: `MIG28E6A`).
