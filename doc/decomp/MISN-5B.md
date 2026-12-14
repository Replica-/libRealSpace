# MISN-5B: the remake against GOG's original (2026-12-14, in progress)

Same method as `MISN-4C.md`. Original: `m3c_watch.py 420 2 out/m5b/orig1.txt`, `m3c_watch.py 280 2
out/m5b/orig2.txt`, save state `misn5b_accel` (about 120 s in, the first MiG-21s accelerating back after their first
pass), `M3C_NOW=1 m3c_watch.py 70 0.5 out/m5b/accel1.txt` from it, `mass_watch.py`. Remake: autotest `m5b.txt`
(= `m4c.txt`), `m5b_short.txt` (to frame 24000), seeds 1-3 (identical up to the first kill: no random draw decides
anything before it).

## The mission

Giza (area 1, 96000, -103000): three MiG-21s at a time (#4-6, then #7-9 after 3 kills, program 5), two Mirages
(#10, #11) defending two TU-20s (#14, #15) that bomb the pyramids; Billy (#13) follows the player. Hands-off, the
player never gets past the first wave in either game.

## What agrees

- The autopilot: one jump, stopping where the Giza area begins; the next presses do nothing.
- At 95 s (real time) the player is at (91.5k, -99.2k) in the remake and the three MiG-21s are 1.0-1.8 km away in
  both; they pass, slow to 110-180 m/s around 105-116 s and come back.
- The MiG-21's flight: mass 7780-7802 kg in the original (`mass_watch.py`, the force sum's divisor) against the
  remake's 7918; thrust term about 79 kN at 4 km (the remake's 88.2 kN less the altitude lapse); acceleration at
  full throttle, in game seconds, 7-8 m/s^2 at 150-250 m/s and 5-6 at 260-300 m/s in the original (`accel1.txt`),
  about 6.7 at 200-250 m/s in the remake. (A first reading of 3.6 against 6.4 mixed real and game time and took the
  MiGs while they turned.)
- The remake's MiGs attack with the gun from about 1.35 km (51 attacks, 381 gun frames) and every round falls short
  (the TRCR flight, `MISN-4B.md`); no hit on the player in 500 s in either game.

## Differs: when the MiGs come back, and Billy's engagement

- Original: around 160 s the nearest MiG is 3.7 km off (the others 5.8 and 8.7); a MiG attacks from about 1 km at
  220-250 s and Billy engages then (s3/3), shooting it down about 15 s later (run 2: engaged 224 s, down by 235 s;
  run 1: engaged by 248 s, the one kill at about 350 s).
- Remake: MIG-21A is 1.7 km off at 165 s, gets on the player's tail and Billy engages at 150 s real (164.7 game,
  radio "You've got one on your tail"); his kills come at about 254 and 309 s.

## Why: the turn after the first pass

State `misn5b_pass` (about 92 s in, the MiGs 0.9-1.5 km off and closing), `m3c_watch.py` every 0.5 s
(`out/m5b/pass1.txt`), against the remake's `m5b_fine.txt` (actors every 12 frames, 90-140 s). Pilot records
(`pilot_levels.py`, new: level +B0h and ATRB +B1h..B9h of every aircraft): 91A6 = MIG-21A level 2 (FL 14), 8C6A =
MIG-21 #6 level 1, 8E2A = MIG-21R level 0, Billy level 2: the same as the remake's.

After the head-on pass every MiG stays in its pursuit and turns back after the player:
- Original MIG-21A: 3D turn 13-20 deg/s, about 6-7.7 g, path -35 -> -11 deg, speed 268 -> 221 m/s over 4.5 s
  (about 10 m/s^2); still turning 9 s on.
- Remake MIG-21A: 21-25 deg/s, 8-9 g, speed 283 -> 136 m/s in 6 s, round in 5 s and then straight for the
  player, back to 280 m/s by game 128. Its controls tick by tick (`SC_PILOTLOG=MIG-21A SC_PILOTLOG_EVERY=1`): the
  bank hunts between -20 and -117 deg for about 4 s (full roll stick, pitch stick only within 15 deg of the bank
  target, as GOG's 13fc controller), then full pull at a steady 65 deg bank for 2.8 s, 230 -> 143 m/s (31 m/s^2).

The command is the same in both: the original's alpha command (`alpha_all.py`, new: GOG 5401:0812 for every
aircraft with logging breakpoints) has MAX_G 8 for the MiG-21 and a load demand of 8 / 6 / 4 G for levels 2 / 1 /
0 (pitch stick 16 / 12 / 8 of 16), var38 about 9, the alpha command 5.5-10.5 deg as m / q / gain x 1.5 x g - 3
(gain 4.5). In the original the level-2 MiG's demand was 8 in 222 frames of 372, 0 in 109, 3 in 41.

So the original's MiG makes less of the same command and loses far less speed doing it.

## The cause: the original turns the airframe by less than its rate

Read live from `misn5b_pass` with logging breakpoints (new probes):
- Forces (`force_all.py`, the force sum 5401:061b for every aircraft at the mass call's return 5401:0712; the four
  vectors in kN): the lift is gain 4.5 x q x (alpha + 3), the drag the remake's polar (Cd 4.9 at 4.4 deg effective
  in both), thrust 79.9 kN at full throttle. The MiG's body alpha (lift direction in the body frame) stays at
  0.7-2 deg for seconds while its command is 5.1-8.4: the lift, 440-610 kN, is 6-7.7 g where the remake's alpha
  reached its command and gave 9.
- The pitch servo (`servo_all.py`, 52e0:0bb0 at the square root's returns): the remake's law, q' = q x 0.2 / 100;
  the MiG's pitch rate is 28-31 deg/s, at its target.
- The attitude step (the rows before and after the object's +30h call, 4000:8002 / 8017): for a pitch angle of 1.2
  deg a frame the nose turned 0.2-1.1 deg, 51% on average. GOG turns its 24.8 integer matrix with a byte cosine
  table and floored products, then rebuilds the rows by cross products (GOG_BUILD.md, "The attitude step").

**Ported** for AI planes (`SCJetpPlane::gogRotate`). The remake's MIG-21A now turns 14-20 deg/s at about 7.5 g
after the pass and bleeds 277 -> 164 m/s in 6.6 s (before: 21-25 deg/s, 8-9 g, 283 -> 136 m/s in 6 s; original
13-20 deg/s, 6-7.7 g, about 10 m/s^2). Billy's kill comes at 367 s game (one kill, as the original's run 1 at about
350 s real) where it came at 254 and 309 s.

Billy's "one on your tail" call and engagement on the lead MiG's second pass: **the original does the same**
(2026-12-14, `six_watch.py`, new: logging breakpoints on both writers of the tail threat DS:5096, the radio call and
the air-engaged state, so the game is never stopped). From `misn5b_pass` (deterministic: two loads gave the same
frame) MIG-21A's pursuit tick (16e0:0105) marks the player's six once it is in gun range right behind, and in the same
frame Billy calls 10h (forced) and enters the air-engaged state 1911:090e; the attack aim helper (1499:0615) marks it
on the later attacks (`out/m5b/six1.txt`, `six2.txt`). Times on one clock, game seconds since the mission was loaded
(the original: Billy's pilot +E0h, 139.08 at `misn5b_pass`; the remake: the radio's game time):

| | first pass, lead MiG closest | Billy engages | gap |
|---|---|---|---|
| original (`misn5b_pass`) | 139.7 s (1.07 km) | 224.1 s | 84.4 s |
| remake (`m5b_six.txt`) | 98.3 s (0.79 km) | 170.7 s | 72.4 s |

The original reaches the Giza area later on this clock (its start sequence and take-off; not the fight). The earlier
"the original's Billy does not engage on that pass" came from `m3c_watch.py` flights, which are separate flights of
the whole mission (keys at real-time seconds) and vary: those engaged 110-150 s after the first pass. `pass1.txt`
covered only 10 s of game time after the state and never reached the second pass. Left: the remake comes back 12 s
sooner than this original run, inside the original's spread.

**The turn's speed loss agrees too (GAPS item 23, 2026-12-14).** The remake's MIG-21A (SC_FORCELOG, `m5b_force.txt`)
comes to the pass at 335-341 m/s on full throttle; the speed hold (13fc:0740) then finds it more than 70 m/s over the
wanted 250 and puts out the speed brake (Cd 0.96 -> 10.7, drag 37 -> 444 kN) for about a second, then pulls at
6-7.5 g and goes round at about 150 m/s. The original's `misn5b_pass` run came to the pass slower (294 m/s, idle,
no brake: the 7.7 m/s^2 of the comparison above), but a fresh flight logged from before the last autopilot press
(`runin_log.py`, new: the force sum armed as a logging breakpoint, never polled during the fly-by;
`out/m5b/runin1.txt`) flies the remake's run: full-throttle thrust 74.1 -> 76.5 kN (remake 74.5 -> 77.3) against
19 -> 40 kN of drag at low lift (q about 41500, remake 41000), idle and the brake at the pass (thrust 9.3, drag 413
kN, about 2 s), 50 % about 4 s after the cut and full at about 6 s (remake 4.6 / 5.6 s), the pull over 10.1 s after
the cut (remake 9.6 s) at the remake's post-turn drag and lift (q about 10-11 thousand). `orig3_pre` (310 m/s at
the pass, 169 m/s 11 s later) lies between the two. The pass speed decides the bleed; the remake's is the
original's fast case.

## Side-by-side video review (2026-12-14)

Both games recorded from the start (original: `DBX_CAPTURE` with `DX-CAPTURE`; remake: `SC_RECORD=FILE.mp4`, 30 fps,
one frame in two of the autotest's 60 a second), the remake's keys shifted so they come at the same time after the
runway view (original 10.13 s into its capture, remake 0.9 s). What the review found:

- **Start.** Both open on the same outside fly-around of the runway (the start camera sequence); the first video
  cut the original's away. Not a difference.
- **The autopilot jump.** Three faults, fixed:
  - The G effects ran in every view. GOG's sub_15B67 (loc_15BB5) drains or restores the tolerance only while the
    view is the cockpit (the camera's +34h method returns 6). The line-up snaps the jet level, its lift read under
    -2.5 G, and the remake showed a red-out over the whole fly-by. `SCStrike::updateGEffects` now returns in any
    view other than the cockpit ones.
  - The camera's first frame was its previous position (beside the runway, 2 km off, looking down) because a new
    director camera was first placed by the next tick. `SCCameraDirector::activateCamera` places it at once.
  - In the autotest only: the script ran while the drawn, interpolated state was in place, so the line-up was
    undone by the next frame's restore and the jet kept its climb and heading through the fly-by. The script now
    restores the exact state first (`DebugStrike::autotestTick`), as a key handled in `checkKeyboard` sees it.
  After: an outside fly-by of the level flight, the camera overtaken by it, then the cockpit, as in the original.
- **Hits on the player.** Not a remake fault. `player_hits.py` on the original (state `misn5b_accel`, 600 s): the
  first gun hits after about 320 s of flight, the player shot down at about 470 s. The remake, 750 s with the
  test's script: gun hits (weapon type 8, 7 damage each, the original's amount) at about 250 s and five more around
  500-600 s, with the hit shake. The two flights differ (the scripts fly differently), so the times are not
  comparable; both games do shoot the player.
- **Cockpit dials and HUD altitude.** The remake's dials were guesses. GOG (listing loc_17432/loc_174CA and
  loc_174EE/loc_17598, GOG 10551/105E9, 1060D/106B7) draws one line per dial from the INFO chunk's centre (its 5th
  and 6th words, which the remake did not read), 0 deg at 6 o'clock and counter-clockwise on screen (x = cx + r sin a, y = cy + r cos a; sub_58063 is the sine, sub_580A7 the cosine):
  - ALTI: whole feet = metres x 839/256 floored; one needle of radius 8, colour 29, a turn per 1000 ft.
  - AIRS: knots x 36/85 deg (850 kt a turn), at most 359; a tick on the rim from radius 6 to 8, colour 233.
  - HUD altitude (sub_196F3, GOG 12854): metres x 839/256, floored, where the remake used x 3.28084 (10 ft more
    at 10,000 ft).
  Ported in `SCCockpit::RenderAlti`, `RenderSpeedOmetter`, `RenderAltiBandRoll` and `RSCockpit`'s INFO parsers.
- Sweep 186 = SAME as 185.
- Follow-up (user review of the video): the dials turned the wrong way. The first port took the listing helpers
  the wrong way round: sub_54876 (via sub_58063, table[90 - a]) is the sine and gives x, sub_5483F (via sub_580A7)
  the cosine and gives y, so 0 is at 6 o'clock and the needle turns counter-clockwise on screen. Fixed.
- The remake's cockpit looked narrower in the video: the video showed the original's 320x200 with square pixels
  (16:10) and the debugger's 1200x800 window (3:2). The original was made for a 4:3 monitor (sc.exe's default
  window is 800x600). `SC_WINDOW=WxH` sets the debugger's window; the video now shows both at 4:3.
- The runway fly-by (STARTCAM) was zoomed in about 1.3 times. The COMP header has a FOV word at +0x0E (whole
  degrees, 40) that sub_780A5 passes to sub_6BC12 like every other camera's; the remake ignored it and used a 45
  degree vertical FOV. The sequence cameras now take it as the chase camera does (horizontal half-angle of the
  320x200 picture, centred). The runway stripe, hangar and jets are now the same size in both.
- The hangar by the runway stood 90 degrees off and looked too dark (user review):
  - Heading: the map's object records (area PAK entry 5) carry a 3x3 orientation that the remake read but never
    used; every map object got heading 0. Both MISN-5B hangars have rows (0,1,0) / (-1,0,0). The turn about the
    vertical now becomes the object's heading (it also turns the collision box, which follows the heading).
  - Light: every pixel of the original's hangar walls and roof is one of the texture's own palette colours (walls
    72-105, door 131 = (20,32,12)), whatever the face's angle to the light: textured faces are drawn unlit. The
    LGHT formula itself (sub_A7A10 -> sub_2B49F / sub_2B54A: ambient 3 and light 5 of 8, plus n.L) is the
    remake's, and stays on the flat faces. The remake dimmed textures by it, down to about 40% on walls.
- The runway box stood 14 degrees off the runway. Runway objects (RWYEXT18 here, a model with no vertices) get a box
  built from the TRI overlay's axis-aligned rectangle, and the remake gave them the angle of that rectangle's
  diagonal, stored negative in the unsigned heading (-92 -> 65444, which is 284 modulo 360). The box is along the
  world axes, so the heading is now 270 (a half turn in the renderer's and collision code's 360 - az + 90), in the
  three places that build it (SCMission, SCMissionActors, SCMissionScene). Nothing is drawn for it.
- HUD layout (user review, 2026-12-14): the remake's tapes were approximations. Ported from STRIKE.EXE's gauges
  (ALTI sub_89F00 / loc_196DB, ASPD sub_8A5E0 / loc_19807, HEAD sub_89850; vertical update loc_1AE61, numbers
  loc_1AF1F, horizontal loc_1B0B5 / loc_1B17E, draw loc_1A923):
  - INFO shorts i0..i3 clip window, i4/i5 the tick strip (drawn once, scrolled by (v % i8) x (i10 << 8) / i8 >> 8),
    i6/i7 the caret, i8 units per graduation, i9 graduations to the first number, i11 divisor, i12... number
    points; all relative to the HUD centre. Only the first number is clamped, so a parked jet's speed tape reads
    5 / 0 / -5 / -10. Altitude numbers "05,0" (hundreds of feet, loc_1B81D), left-aligned; speed right-aligned;
    heading 4 centred numbers, centre caret (i6, i7-3)-(i6, i7), waypoint marker at i7.
  - ALTI SHP2, the ground marker, below the caret by the height above the ground (sub_196F3).
  - Text tags: RALT "A%02ld,%ld" (feet above ground), THRO "MIL 0".."MIL 5" / "AFT 1".."AFT 5" from the throttle
    notch (loc_1A719, ds:0BD8).
  - Flight path marker (LADD VECT, sub_16988): the velocity projected with the view's projection; on the boresight
    when parked.
  - HUD shapes go on their own origin (the RLE header's left / top extents), and RLEShape's box clipping tested the
    box without those extents while drawing with them, so shapes ran past the box's right and bottom edges (the
    altitude tape's fifth number showed over RALT).
  - Still different: the original hides WAYP ("D02.0") and the heading tape's waypoint marker without an active
    waypoint (sub_1CE1D(nav+68h)); the remake always has one.
- Pitch ladder ported (LADD gauge: constructor sub_8D0A0, update loc_1B8C8, draw loc_1B95E). INFO s0 pixels per 5
  degrees, s1 centre gap, s2 bar length, s3 end tick, s4 label spacer, s5 rungs (9, centred on the multiple of 5
  nearest the pitch); the ladder slides along the horizon with the flight path marker; horizon +-(s1+s2+s4); labels
  centred at +-(s1+s2+s4) on the rung's height, no sign; all clipped to the HINF box. The "000 NONE" tag looked
  overwritten in the remake: the -10 rung's left "10" lands on it in both games, but in the original its pixels
  fall inside the "O" and "N" (one stray pixel of the "1" under the "O" in the lossless capture), while the remake's
  guessed placement showed it as separate strokes. Dash pattern below the horizon not confirmed (kept every other
  pixel).
- HUD pixel check (parked, 4:3): after the fixes below, 0 of the 625 green HUD pixels in the HUD area differ from
  the original's frame.
  - FrameBuffer lines never plotted their first point: the horizon had a gap at the centre and the heading caret
    lacked its top pixel. Fixed for every line.
  - Ladder dashes below the horizon: 2 pixels on, 2 off, from each bar's left end (lineWithBoxDashed).
  - Text tags sit one pixel up (sub_88CAD: y = 3rd short - 1).
  - Active waypoint (sub_1CE1D on the player's order record, mission + 68h): only a fly-to order (0xA5 waypoint,
    0xA6 area) has one; otherwise WAYP is hidden and the heading tape's waypoint marker is off its window. MISN-5B
    starts on the take-off order (0xA1), so neither shows on the runway. The remake's waypoints now keep the order
    code.
