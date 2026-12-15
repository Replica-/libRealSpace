# MISN-3C: the remake against GOG's original (2026-12-13)

Same method as `MISN-3A.md` / `MISN-3B.md`, compared in game seconds.
- **Original:** `scripts/dosbox_x/m3c_watch.py 330 2 OUT 3 4 4000`: take-off, four autopilots, then every plane
  (position, running maneuver, leader, air target, follow fields, flags 0-5) every 2 s. It sets mission flag 3 = 4 once
  the player is within 4 km of the stockpile, which brings the MiG-29s (see below). Two runs: `out/m3c/orig2.txt`,
  `orig3.txt`. A hands-off run without the flag: `orig1_m2.txt` (`m2_watch.py`).
- **Remake:** debugger autotest `m3c_flag.txt` (`throttle 100`, `pull 120`, `gear`, four `autopilot`, `setflag 3,4`
  at frame 6300, `actors` every 120 frames), plus copies with the autopilot and flag shifted by 30 and 75 frames.
  New autotest command `setflag N,V`. MISN-3C has no friendly AI to lend a profile, so `takeoff` does nothing here.

## The mission

From the campaign_check dump (`dumps2/MISN-3C.txt`): the player (F-16) and actor 2, cast `TEAM0` (the wingman picked
at the briefing; program 7: take off, then FOLLOW the player). Route: NAV 1, the NUCLEAR STOCKPILE (area 3), NAV 2,
land. Area 3 holds two 40 mm guns, a dome, two NUC28 and four refinery targets, each adding to flag 3 when destroyed
(programs 12-15). Program 8 (area 3's update) activates MiG-29 #3 and MiG-29R #4 (FOLLOW #3, then destroy the
player) once flag 3 >= 4. Program 16 activates two MiG-21s at NAV 2 once flag 3 >= 12.

## Fixed: the wingman was missing

The original started straight into the mission casts **Billy** ("Primetime", pilot 1) for `TEAM0`: read live from
the wingman's pilot block (`scripts/dosbox_x/pilot_strings.py`). The remake's game state started with an empty
wingman name, so any mission loaded without the briefing (the debugger, campaign_check) had no wingman: actor 2 got
no profile and no plane. `GameState.wingman` now starts as `BILLY`. The briefing still sets it as before.

## What agrees

- The route. Hands off, the second autopilot stops about 13 km short of the stockpile and both games fly over it at
  about 4.5-5.5 km and keep going north; the later autopilots are refused. The original's player and the remake's
  are within about 1 km of each other at the same game time (`orig1_m2.txt` against `m3c_r2.log`).
- Billy holds the formation slot about 1.07 km behind the player after the jump, in both games.
- After the flag the MiGs come in head-on, pass, turn about (down to 120-150 m/s), then chase the player from behind
  at about 410 m/s (original) with the pursuit (07h), and the MiG-29R flies in formation on its leader.

## What differs

| | Original (2 runs, the same both times) | Remake (3 runs, the same all three times) |
|---|---|---|
| Billy behind the player | 1.07 km -> 2.37 km in 120 s -> 2.9 km at 180 s | 1.09 km -> 1.62 km in 120 s |
| MiG leader | closes to about 2.1 km at about 140 s (beside Billy), then split-S, zoom climb, drops back to 10-12 km | closes to 60-200 m at about 160 s, attacks (22h, gun) from 1.3 km |
| MiG-29R | takes Billy as its air target and attacks him at about 200 s | closes on the player to 280 m |
| Billy engages | at about 195-200 s (state 3, sub-state 3) the MiG-29R | at about 165 s: the tail-threat path, a 4 s break, then 15-21 km away |

The likely cause is the same as MISN-3B's open point: the wingman's slip. In the original Billy drops back about
10.7 m/s (3-4% of the leader's speed); in the remake about 4.4 m/s. With Billy 2.4 km back, the chasing MiG leader
meets Billy before it reaches the player and turns away. With Billy at 1.6 km, it passes him, Billy breaks on the
player's tail threat, and the MiG flies on to the player.

### Inside the formation step (2026-12-13, `form_probe.py 9F3E 80`, `out/m3c/probe3c.txt`)

Measured in the original after the second jump, against the remake's new `SC_FORM_LOG=1` print (the same numbers
per tick, from `SCAIBrain::formationGuidance`):
- The leader's frame nose is short in both games: 0.9448 (original) and 0.9486 (remake).
- **The slot is not the same.** In the original, 17cd:108f gives Billy a slot only about 345 m from the player,
  offset (236, -246, 45). Billy is 360-400 m behind that slot and still falling back: the catch-up (20 m/s cap) does
  not close the gap against the short nose. In the remake, Billy holds a slot about 1.07 km back, within 10-15 m.
  So the remake picks a different slot here. The original seems to use the close one while no enemy is active; MISN-3B
  saw the wide one (1000 m back, 280 m to the side) with enemies about. Next: read which slot 17cd:108f returns in
  this state and compare it with `formationSlot`.
- Caution: the probe's breakpoint slows the original while it samples (DS:322B 20.76 fps, 322F 12/256), so speeds
  read during probing are approximate.

**Correction (same day):** those distances were wrong (positions from different frames). Recomputed from same-frame
positions, the remake's Billy holds the close slot (|offset| 364, `SC_FORM_LOG`) at about 377 m from the player
until the MiGs come. With enemies active he takes the wide slot at about 1.1 km, as he should. The original's Billy
never holds the close slot: he sits 290-300 m straight behind it (to slot (59, 250, 62)) and drifts back, from about
470 m after the jump to 1.2 km at 167 s and 1.64 km at 260 s, without any MiGs.

The leader's nose after this jump is (52, 238)/256 in the original against (53, 237)/256 in the remake: not the cause.

### The cause: the original's frame rate

17f2 builds the motion with DS:322F (the frame time, truncated to whole 1/256 s) and sets the velocity to the motion
x DS:322B (the frame rate, capped at 25). Their product is the share of the leader's step the wingman keeps each
frame: 0.977 at the 25 fps cap (10/256), but 0.92-0.99 below it (21.5 fps: 11/256, 0.924).

Logged undisturbed with a logging breakpoint at 1911:21a8 (`scripts/dosbox_x/fps_slot_log.py 9F3E 90`, 1498
formation steps, 88 s emulated): the original flies this part at **22.85 fps on average**, not 25. Frame times:
10/256 x688, 11/256 x500, 12/256 x218, 13/256 x76, 14/256 x14, 16/256 x2. Mean kept 0.960; Billy falls back 8.7 m/s
(slot distance 732 -> 1495 m).

The remake ticks at a fixed 10/256 s with 322B = 25 (item 15), so it always keeps 0.977, and the catch-up holds Billy
on his slot. So the slip is an effect of the original's frame rate on DOSBox's 25000-cycle machine. On a machine fast
enough to hold 25 fps, the original's wingman holds formation as the remake's does. Matching the slip means modelling
the slower machine's frame times (not done; a decision for the user). MISN-3B's "slip starts 60 s late" is very
likely the same effect.

### Modelled: the original's average frame rate (2026-12-13)

The user chose a global average over per-mission frame-time profiles. Every frame logged after take-off
(`scripts/dosbox_x/fps_log.py`, a logging breakpoint at 5c6a:2f91, the return from the frame timer 5b34:050f;
`fps_survey.sh` flies take-off and four autopilot jumps) gives the share 322B x 322F / 256 kept per frame:

| Mission | mean 322B | kept |
|---|---|---|
| MISN-1A | 20.8 | 0.961 |
| MISN-2A | 17.7 | 0.970 |
| MISN-3A | 23.4 | 0.965 |
| MISN-3B | 24.7 | 0.971 |
| MISN-3C | 23.1 | 0.962 |
| MISN-5A | 24.7 | 0.972 |

Average 0.967 = 24.75 x 10/256, so `GameTimer::ORIGINAL_FPS` = 24.75 now stands in for 322B wherever the remake
reads it: the formation step (1911:214c), the attitude servo (52e0:0bb0, `SCJetpPlane` ORIGINAL_FPS) and the
parachute weathervane (same routine). The simulation still ticks 10/256 s.

The original's other readers of 322B, per `scripts/dosbox_x/caller_log.py` over a flight: 52e0:0bb0 runs twice a
frame (from 5401:0bac and 5401:0f48), 5401:26d9 once a frame (from 4772:0eb7; its 322B read limits a rate in the
ground constraint, on the ground only), and the roll command 5401:0be2. 52e0:0302 (a vtable method that scales a
vector by 322B) and 297b:01ac were not called at all in 30 s of flight. The remake's roll command limits the rate
change with `rate_limit_dps x dt` and does not use 322B (not changed).

Result: Billy now falls back in the remake too. The slot distance holds at about 25 m after the jump, then grows
steadily, at about 10 m/s by the end: 1.4 km at formation step 6200 (about 240 s). The original's Billy: 8.7 m/s,
1.64 km at 260 s. The difference left is the start: the original's Billy is about 470 m behind after the jump, the
remake's on the slot.

Open: the frame timer's call site sits in a loop (5c6a:2f8c, jumped to from 5c6a:307a), so counting timer calls
overcounts drawn frames, and the game-time-per-emulated-second figures from those counts (0.94-1.13) are not
reliable.

### After the jump, second by second (2026-12-13)

`M3C_EARLY=1 m3c_watch.py` samples the original from the first autopilot on (`out/m3c/jump_watch.txt`). Billy's
distance from the player against game seconds after the second jump, against the remake's autotest (`actors`, frames
converted to game time at 1.098):

| game s | 0 | ~5 | ~11 | 20 | 30-33 | 40-44 | 50-55 | 60-66 |
|---|---|---|---|---|---|---|---|---|
| original | 206 | 269 | 374-385 | 421 | 458 | 496 | 549 | 611 |
| remake | 224 | 329 | 355 | 356 | 368 | 389 | 421 | 463 |

Both start on the jump's line-up slot (200 m abeam, 100 m back), slow to about 170-180 m/s against the player's
200 and drop back to the formation slot. **Fixed:** 17cd:108f builds the slot on the leader's frame vectors unscaled,
and after a jump the player's are short (frame nose 0.945): the original's offset is (236, -246, 45), 341 m across
(360.6 x 0.945) and 45 m up (50 x 0.945^2). The remake normalised them (360 m, 50 m); `formationSlot` now scales
the side and nose by `frame_nose_scale` and the up by its square, and gives (236, 45, 248), 345 m, the same.

Left: the original's Billy keeps falling back from the moment he reaches the slot (4 m/s, rising to 6); the remake's
holds there for about 20 s and then drifts the same way. The original's keep factor varies from frame to frame
(0.92-0.99, with the frame time), the remake's is the constant 0.967.

### The start after the second jump, fixed (2026-12-15, GAPS item 17)

Original state `misn3c_pre2` (`fly_save.py 53`, before the second A press); `form_probe.py 9F3E` from the press
(`out/m3c/probe_jump3.txt`), turned into the leader's frame. Remake: `SC_FORM_LOG=1` with `m3c_form_long.txt`
(`FORMREL` lines, `m3c_f17c.out`).

| s after the jump | 0 | ~1 | ~2.3 | ~3.5 | ~4.5 |
|---|---|---|---|---|---|
| original along / across (m) | -100 / 199 | -125 / 158 | -175 / 92 | -207 / 72 | -236 / 90 |
| remake before | -109 / 200 | -140 / 213 | -169 / 228 | -193 / 245 | -210 / 262 |
| remake now | -141 / 173 | -154 / 142 | -199 / 98 | -223 / 89 | -238 / 97 |

The slot is 190 m back and 285 m across in both. Billy's first-frame sideways speed (about 82 m/s against 175 m/s
forward) says his 4 s nose history points 28 deg left of the new heading: the leader's heading before the press.
GOG records no history during the fly-by. The remake's wingmen thought through it (204 frames of the line-up
heading), and the jump's event pass ran their think before moving them, which dropped Billy out of formation and
refilled the history. Both fixed (`SCStrike::autopilotCompute`, `SCMissionActors::autopilot_held`).
