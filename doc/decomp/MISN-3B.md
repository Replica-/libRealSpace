# MISN-3B: the remake against GOG's original (2026-12-12)

Same method as `MISN-3A.md`: four remake runs (debugger autotest, the autopilot keys shifted by 0, 30, 75 and 150
frames) and original runs with `scripts/dosbox_x/m3_watch.py`. That script prints every plane's position, running
maneuver and air target each sample, plus the follow-order fields (formation +162h, state +136h, engaged sub-state
+14Dh, reaction +1EAh) and game time.

## The mission

Player (F-16) and MIGUEL (#3, F-16, team 1, "Zorro", FOLLOW the player). MiG-29 #5 (order A7h) with MiG-29Rs #6 and
#7 on FOLLOW #5 spawn after the first autopilot, about 3.6 km from the player. MiG-29 #8, MiG-29R #9 and four MiG-21Rs
(#10-#13) stay inactive within 200 s in both games.

## What agrees

- The three MiG-29s chase the player from behind. The leader runs the pursuit and the wingmen hold formation
  600-900 m off it, in both games (original: form 1, state 0).
- Miguel is in formation (original: form 1, state 0) until the MiGs arrive.

## What differed, and why

- **Original:** about 110 s (game) after the autopilot, Miguel goes to state 3, sub-state 3 with the MiG leader as
  target. That means he fights at once: the leader was within 60 deg of his nose (1911:090e). He attacks it (16h).
  The leader turns on him (16h on Miguel at about 126 s). Then both MiG wingmen leave formation and chase Miguel
  (state 3, sub-state 3). Their leader's query (1911:21e3 -> 175b, the remake's `escortQueryLeader`) gives them its
  target.
- **Remake:** Miguel holds exactly 1058 m behind the player. When the MiG leader closes inside 1400 m of the player
  and sets the player's six latch, it is still beside Miguel (bearing 140). So Miguel breaks for 4 s (sub-state 1)
  instead of fighting, ends up 8 km away, and the MiG wingmen never leave formation.
- The difference is Miguel's place. In the original he holds the slot (1000 m back, 280 m to the side, 40 m up) at
  first. Then he slips back steadily: 1000 m at 20 s, 1530 m at 95 s, about 2-3% of the leader's speed. Gwen's
  0.96-0.98 speed ratio in MISN-3A is the same thing.

### The cause of the slip: the player's frame nose after the autopilot jump

Read live inside 17f2 (`scripts/dosbox_x/form_probe.py`, a break at 1911:21a8): the step, the catch-up (20 m/s) and
the correction (25/256) are what the port computes. But the leader nose 17f2 reads (vtable +3Ch -> +0Ch, the frame
at object +2Ch) has length **0.9444** when the leader is the player: (68, 232, 0)/256. Every one of the 32 history
entries is that vector, so mean nose x step is 5.6% short, the correction makes up part of it, and the wingman
moves 9.63 m a frame to the leader's 9.71.

Where it comes from (`scripts/dosbox_x/ap_nose.py`): before the autopilot key the player's frame is a clean unit
one (pitch 43.9, |nose| 0.997). Right after the jump it is (68, 232, 0)/256 with a unit span and up = (0, 0, 1).
The heading is the jump direction (16.3 deg), normalized with GOG's approximate length (sub_5593A -> sub_5828E, up
to ~6% long), which leaves the nose short: (15898, 55092) / 60557 = (67, 232)/256. The player's flight model
does not touch the frame while the stick is centred (the same 0.944 for 100+ s); the first roll rebuilt it as a
unit one (`nose_find.py`, a 1.2 s roll: |nose| 0.998).

The remake now keeps that length (`SCPlane::frame_nose_scale`, set by the jump, cleared by the first stick input)
and the formation stores the leader's nose scaled by it (`SCAIBrain::formationGuidance`).

### The first guess (not the cause)

GOG's formation guidance (1911:17f2) matches the remake's `formationGuidance` step for step: the slot from 17cd:108f
(the mission's slot +137h with enemies about), the 4x range test, the 15 deg join, step = leader velocity x DS:322F,
the 20 / 50 m/s catch-up, the 25/256 or 76/256 correction, and the 32-entry nose history. At the end it sets the
wingman's velocity to the motion x **DS:322B** (vtable +50h).

GOG's frame timer (5b34:07b2) sets DS:322B = frames per second, clamped to 2..25, and DS:322F = 1/322B truncated
to 1/256 s (also the frame step). Read live (`scripts/dosbox_x/step_globals.py`) at `cycles = fixed 25000`:
322B = 25.000, 322F = 10/256, so 322B x 322F = 0.977. That looked like the cause, but it is not: at 18000 cycles
(`DBX_CYCLES=18000`, 16-21 frames a second, under the cap, 322B x 322F within 1% of 1) Miguel still slips, from
1000 m to 1960 m behind in 112 s. The cause is the frame nose above.

The remake now steps its simulation at the original's 25000-cycle rate, a fixed 10/256 s (25.6 a second), and
draws in between (see `GameTimer::SIM_DT`), so frame-counted behaviour lines up with these runs.

## Recheck (2026-12-13)

After the original's average frame rate (`GameTimer::ORIGINAL_FPS` 24.75), its game clock (1.098x real time) and the
formation slot built on the leader's short frame (`MISN-3C.md`), the remake's MISN-3B (debugger autotest
`m3c_form_long.txt`: manual take-off, autopilot at frame 2400, `actors` every 120 frames) gives Miguel, in game
seconds after the jump:

| game s | 13 | 24 | 46 | 68 | 90 | 101 |
|---|---|---|---|---|---|---|
| Miguel behind the player | 998 | 1012 | 1093 | 1231 | 1411 | 1513 |

Original: 1000 m at 20 s, 1530 m at 95 s. Miguel then fights the MiG leader ("wingman engages AMMIG29: fights",
bearing 51) at 170.8 s of mission time, about 123 s after the jump, where the original's goes to state 3 against the
leader about 110 s after the autopilot. The earlier remake broke for 4 s instead.
