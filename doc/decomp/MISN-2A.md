# MISN-2A ("Learjet Intercept", Turkey): the remake against GOG's original (2026-12-11)

Both games were flown with the same inputs and the same hands-off flight. The original ran under the DOSBox-X
debugger; the remake ran in the headless debugger autotest.

- **Inputs (both games):** take-off at full throttle, pull up, gear up, then four autopilots (to "Way Area", where
  the Learjet scene starts), then hands off. Original: `scripts/dosbox_x/m2_watch.py` (fly2a's keys, plus every
  aircraft and the mission flags every 5 s of wall time). Remake: autotest `takeoff` / `noai` / `gear` / four
  `autopilot`, with `actors` and `prog` every 300 frames. The `prog` command now also prints the mission flags.
- **Flags in the original:** `scripts/dosbox_x/m2_flags.py`. GOG keeps the mission block pointer at DS:36F2 (the
  listing's word_706A0, read in FUN_5c6a_02aa = sub_51106). Its +48h is the flag count and +4Ah a far pointer to
  the flag words. The count reads 9, as in the mission file's FLAG chunk.

## The mission

Cast and programs, from `scripts/mission_misn2A.txt`:

- Player (F-16) at Wildcat Base. Mission program 0: take off from WP 1, fly to area 3 (the TWP base area), fly to
  WP 2, play message 1, land at WP 2.
- Zone 1 (TWP base) spawns relative to the player after the autopilot:
  - JANET (#0, F-16, team 1, callsign Vixen). Programs 3 and 4: destroy target 11 until flag 5 is set, play
    message 21 once (flag 4), then follow the player.
  - LEARJET (#11, team 255, "Pigeon"). Update program 5: wait 3 s, then INSTANT DESTROY target 11 (itself).
    On-destroyed program 6: opcode 80h 2, then set flags 5 and 1.
  - Two Su-27s, TWPGOON #12 and TWPGOONR #13. Program 7: destroy the player.
- MiG-29s #14 and #15 are in the cast (scene of area 2) and never appear in either game.
- Success: flag 1, which the mission program copies into the gameflow registers (STAT). Wildcat Base's part
  program plays message 20 ("Mission accomplished. Return to base.") once flag 1 is set (flag 3).
- So the Learjet is scripted to die 3 s after it appears, and its death is what wins the mission.

## What happens

| | Original (GOG, DOSBox-X) | Remake before the fix | Remake after the fix |
|---|---|---|---|
| Zone 1 spawn after the autopilot: Learjet / Janet offset from the player (x, z) | (-1650, -1221) / (-2805, -266) 5 s after | (-1525, -1187) / (-2672, -240) 5 s after | same |
| Su-27s at spawn | (-101746, 3632, -110690), (-101116, 3634, -109920) | (-101660, 3627, -110582), (-102297, 3627, -111353) | same |
| Learjet after its 3 s timer | Becomes a wreck: climbs to about 2880, then dives east about 3.6 km and is out of the object list about 31 s after spawning (two runs) | Removed in mid-air (alive = 0, frozen at 2656); its on-destroyed program never runs | Becomes a wreck and its on-destroyed program runs; it falls under gravity and drag and hits the ground about 25 s after the kill (see "Wreck fall") |
| Mission flags after the Learjet | `0 1 0 1 1 1 0 0 0` (flags 1, 3, 4, 5) | `0 0 0 0 0 0 0 0 0`, never set | `0 1 0 1 1 1 0 0 0` |
| Radio | see "Radio" below | "Target sighted" only | see "Radio" below |
| Janet | Stays about 1.5 km from the player | Same | Same |
| Su-27 attack on the hands-off player | Missiles from 3-4 km behind, plus gun hits (earlier runs: one missile and three gun hits) | Sidewinders from 2.9-3.6 km; three missile hits | Five Sidewinders from 3.0-4.3 km; one hit (46 fuselage + 20 cockpit) kills |
| Player shot down | 64-71 s after the first autopilot (game time) | about 67 s | about 65 s |
| After the player's death | (not followed: the flight ends) | Janet kills TWPGOON #12 | (not followed) |

## The fix

The remake's INSTANT DESTROY (opcode 94h, `SCProg::opInstantDestroyTarget`) set `is_destroyed` and cleared
`is_active` itself. `onMissionUpdate` then skipped the destroyed event, which is what runs the on-destroyed
program. A killed aircraft also stopped being simulated and hung in the air.

The listing's case 94h calls sub_524EB (GOG 5E271, an exact match). sub_524EB kills the world object through its
controller (sub_6BFBF -> sub_9B78D, vtable +0Ch). Then sub_524B4 clears the active bit, sets the destroyed bit and
runs the object's on-destroyed program (+4Ah) at once.

The remake now kills only the object. The destroyed event runs the program; for a ground object the event also
clears `is_active` and swaps in the destroyed shape. An aircraft flies on as a wreck until it hits the ground. The
kill is not credited to anyone.

This mattered beyond realism: before the fix, flag 1 could only be set if the player shot the Learjet down within
its 3 s. So in normal play MISN-2A could not report success in the remake. campaign_check hid this, because its
kill weapon shoots the Learjet as soon as it appears.

## Radio

Both games were flown with the same inputs and every message logged at the point where it is queued.
- **Original:** `scripts/dosbox_x/radio_queue_watch.py`. It breaks on the queue routine 27b1:0096 (sub_1EAC5) and
  the show routine 27b1:042c (sub_1EE5B). The queue gets the sender's radio record and a message number. Decode the
  number with the remake's `msgs` autotest table for that sender.
- **Remake:** the debugger's `RADIO queued / shown / dropped unheard` lines, which now carry the game time.

A first logger re-armed its breakpoint on a timer. It missed the second of two messages queued in one frame, which
at first looked like a difference in Janet's message 13. The logger now re-arms at the caller's return point.

Queued, in order:

| Original (frame) | Remake before | Remake after |
|---|---|---|
| 1572 Janet 0C "Target sighted." | 33.4 s, same | same |
| 1619 Learjet 0A "Breaking up... I'm finished." | **missing** | 36.4 s, same |
| 1619 Janet 0D "One for the history books." | 36.5 s, after the base's | 36.5 s, same |
| 1620 Base 14 "Mission accomplished. Return to base." | 36.5 s | 36.5 s |
| 2321 Janet 11 "Missile closing on your position!" (one run in three) | none | none |
| 2356 Janet 10 "Hostile at six o'clock!" | **twice** at 83.5 s | once, 83.5 s |
| 2581 Janet 12 "Leave him to me." | 84.9 s | 84.9 s |
| none: the original stops simulating within a few frames of the player's death | Bouncer 0D taunt at the player's death | same |

Janet's 0D is her PLAY MESSAGE 13 (program 4). In both games it comes out in the frame of the Learjet's death.
That fits the program waiting at its DESTROY TARGET 11 order until flag 5 lets it skip past (the remake's opcode
trace shows this; the original's was not traced).

Fixed:
- **The Learjet's call.** The original's scripted kill makes the pilot say 0Ah through the gated radio call
  (1911:129a, forced 0), as the weapon kill handler does. `opInstantDestroyTarget` now says 0Ah for an aircraft.
  The kill handler's eject roll (9 instead of 0Ah) was not checked for a scripted kill.
- **Janet's double six call.** The original makes the forced 10h of the threat engage (loc_BAE2 in the follow
  handler sub_B953) first. Its six-call routine sub_BD3F runs at the end of that handler, so the gated repeat is
  refused: Janet's VB is 10, the same message costs 3, and it needs 60 s. The remake runs the leader calls from
  SCStrike every frame before the mission update. That update runs the think through its events, so the leader
  calls saw a newly latched tail threat one frame before the think and said the gated 10h first. They now use the
  threat as of the brain's last think (`tail_threat_thought`).

Shown (original, 27b1:042c): only 0C and 11. The three messages of the Learjet's death expire unshown in the
original. The run pressed the next autopilot about 2 s after they were queued, and no message is shown during the
original's autopilot fly-by. 10 and 12 were not shown either; the player had been hit by then, and RADIO damage
would stop delivery, but that was not checked. In the remake, the Learjet's 0A and Janet's 0D are shown; the base's
14 waits behind them and expires unheard 8 s after it was queued. So whether "Mission accomplished" is heard depends
on timing in both games. The remake's autopilot is a jump, not a fly-by, so delivery during it is not comparable.

## Wreck fall (GAPS 13)

Original: `scripts/dosbox_x/wreck_track.py` samples the Learjet from 3.6 s after its kill until it hits the ground
about 20 s later. Speed 140-185 m/s; the horizontal speed falls from 145 to 93 m/s and the sink grows to 141 m/s.
Fitted against gravity plus drag along the velocity (a = g - k|v|v), the horizontal deceleration gives
k = 1.3-2.9e-4 per metre and the vertical acceleration then matches within noise. So there is no lift and no thrust.

GOG's code: the kill handler (sub_9D770) calls the flight block's on-destroyed (vtable +18h, 5401:2e62, reached
through the adjustor thunk 4505:11cb). It sets flight +96h bit 5, the bit an ejection sets, and +98h = random(100h).
With bit 5:
- the force sum (5401:0631) drops thrust and aero forces (GAPS 10);
- the angle-of-attack command +16h (5401:0855, the listing's sub_48862 loc_488C3) and the sideslip command +1Ah
  (5401:0e71) are zero. The servos still run, so the nose weathervanes into the airflow and only the parasite drag
  is left;
- the roll (5401:0be2) steps toward a random rate, (+98h - 80h) x (+92h) >> 8, instead of following the stick.

The remake's wreck used a model of its own. It cut the forward speed by 1.5, raised the spoilers and dropped the
lift, and it held the wreck's attitude, so alpha and beta grew to the stall. The induced drag then held it to about
35 m/s. `SCJetpPlane::onPlaneWreck` now sets `wreck_flight` and the random byte. The force sum, the two zero
commands and the roll follow GOG. Remake run (MISN-2A, `where LEARJET` every second): k = 1.4-2.3e-4 per metre, the sink reaches 152 m/s, and
the wreck hits the ground about 25 s after the kill.

The units taken for the roll step (+8 as deg/s in 24.8, +92h as `maxRollRate()`) were not checked live. The zero
commands also apply to an empty jet after an ejection, which sets the same bit.

## The Learjet before its kill

Original: `wreck_track.py` from the spawn (frame 1583, the first frame after the autopilot fly-by) to the ground.
Remake: `where LEARJET` every 10-20 frames, and the new `PLACE` log line of `placeRelativeToPlayer`.

| | Original | Remake |
|---|---|---|
| Spawn offset from the player (x, z) | (-1657, -1219) | (-1650, -1200) |
| Spawn velocity (x, z) | (106, -85), level | (109, -89), level (mission speed 140, heading 50.4) |
| First 3 s | climbs at a steady ~48 m/s from the first frame, accelerates to ~180 m/s, turns ~40 deg right | level, then a gentle climb (~20 m/s at the kill), ~140 m/s, turns ~20 deg right |
| Height at the kill | ~2790 (+160 m) | ~2655 (+30 m) |
| After the kill | coasts up to 2883, then falls | coasts up to 2688, then falls |

The spawn agrees. GOG's placement (sub_51EDC -> sub_53363, an exact match) also sets a heading-only orientation and
the mission speed along the nose, as the remake does. The difference was the Learjet's goal.

Read live (`scripts/dosbox_x/maneuver_watch.py`): from its spawn to its kill the original's Learjet flies maneuver
15h, the navigate maneuver (pilot +0Dh -> vtable 02CC). Its pilot has no order (+10Ah = FFFFh) and the goal list
order (17cd:05e8), combat (1521:0d8a), wander (17cd:0936). `scripts/dosbox_x/goal_watch.py` breaks on those
routines: other pilots called the combat goal every frame, the Learjet's never did.

GOG's code: "no order" FFFFh is an entry of the order table (17cd:090a). Its completion test (05bc -> 05a0) holds
while the aircraft is airborne; the flag it tests, `[[flight]]+20h`, is the on-ground flag of the flight code. Its
handler 17cd:066b flies to the station point (1521:01ae, the remake's `navSolutionToPoint`) or else wanders
(17cd:0936), and returns "acted". The combat goal behind it is never reached, so an airborne AI without an order
fights only through the engage reaction. The wander's climb (height above ground, clamped to +-1000 m) and full
throttle explain the original's 48 m/s climb, the acceleration and the turn.

The remake's `executeGoalAction` returned false for no order, so its Learjet fell through to combat and pursued the
player. It now runs GOG's handler (`SC_LISTING_COMBAT` keeps the old path). Remake after the fix: climbs at about
50 m/s from the spawn, turns right as the original's does, speeds up to about 195 m/s, and is at about 2770 at its
kill (original about 2790).

The `wreck_track.py` runs found two traps in the original:
- Its autopilot fly-by holds the frame counter until a key or its own end.
- Polling the debugger every 0.1-0.15 s during the fly-by crashed DOSBox-X twice; the bridge then reported a reset
  connection. The script now leaves the debugger alone for 7 s after the autopilot key.

## Left

- The original's fight after the player's death was not followed (it stops simulating).
- Radio delivery during the original's autopilot fly-by and with RADIO damage was not read in its code.
