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

## Several runs per game (2026-12-12)

**Original**, two more runs with `scripts/dosbox_x/m3_watch.py 220 1.0` (new: the player, Gwen and every MiG, their
position and running maneuver every second, light reads; the full object list only every 20 s). Samples where every
plane reads "vt 0000/0374/800A" at once are bad reads (the pilot block was not mapped at that moment) and are ignored.
In both runs:
- Both MiG-29s run the pursuit (07h) on the player for about 180 s with no gap longer than a few seconds. They pass
  about 0.5 km and 1.1 km from the player 20 s after the autopilot, open to 6 km, then close again to 1.5-2 km.
- Attack maneuvers (16h): one run had one at 215 s; the other had none. Near the end, one MiG switches to Gwen
  (14h fly direction, split-S, zoom climb, attack).
- Gwen has a MiG as her air target (+1F2) from the first sample. She runs a pursuit while staying 1-2 km behind the
  player (the follow order's state 0 runs a pursuit on its leader, 17cd:0bd6, so this is following). She ran an
  attack on the MiG at 219 s in one run.

**Remake**, four runs with the autopilot keys shifted by 0, 30, 75 and 150 frames (the debugger's random seed is
fixed, so the timing is what varies the fight). Before the fix, in three of the four runs, MiG-29 #4 chose the
zoom climb (maneuver 4) 22-24 times in a row after the head-on pass. With the player behind it, it flew straight
away, climbed to 10 km and ended 33 km away. #5 followed it. Neither came back.

### Fixed: the zoom climb's and the Immelmann's scores (GOG 1797:020e, 1797:0086)

Re-reading 1797:020e with `dis_gog.py`: the score starts at **0**, not 3. Only a zoom climb right after another one
gets 9 (under 1000 m) or +3. The "1000" and "floor" tests read DS:4E91, the **height** above ground, not the
distance. The remake's first zoom with the player behind scored 6 against the pursuit's 5, so it won. Each repeat
then won again: 3 + 3 = 6 and +2 under 1000 m. In GOG a first zoom high up scores 1 or 3 and loses to the pursuit,
so the MiG turns back. The Immelmann's +3 (1797:0108) is also for height under 1000 m, not distance. The jink,
pursuit, climb-out, slow recovery and split-S evaluates were re-read and match the port.

After the fix (four remake runs): both MiG-29s pursue the player 1-6 km away for the whole 200 s and turn back as
the original's do. They make 3-7 attack passes per run (MiG-29 #4 3-5 on the player, #5 0-4), at about 1 km. Gwen engages MiG-29 #4 through the tail
threat at about 145 s ("Bogey on your tail!"). The original's MiGs made 0-2 attack passes in the 220 s runs. That
looked like a difference, but those runs were measured in wall time. The original runs slower than real time
(frame step 0.039-0.05 s at about 16-20 frames a second), so 220 s of wall time is only about 140 s of game time.
`m3_watch.py` now prints the frame step and the game seconds.

**Speeds agree:** in the pursuit, both games' MiG-29s fly 1.27-1.30 times the player's speed. They close
0.26-0.30 m on the player for each metre the player flies. Per metre of the player's path, the MiGs turn about and stop
opening at the same point in both games.

**One long original run (420 s wall, 294 s game):** the MiGs close to 1.5-2 km about 100 s (game) after the
autopilot. At about 110 s one MiG switches to Gwen (air target 9F26) and runs attack passes on her (16h, six times
in 70 s). The other does a split-S and a zoom climb, opens to 10 km, comes back and attacks the player at 1.3 km at
about 290 s. In the remake, Gwen engages and the first attacks start about 116 s after the autopilot. So the
fight's timeline now agrees in game time. The remake's MiG-29R attacks Gwen in some runs; the original's lead
MiG did.
