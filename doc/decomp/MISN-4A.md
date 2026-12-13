# MISN-4A: the remake against GOG's original (2026-12-13)

Same method as `MISN-3C.md`, compared in game seconds.
- **Original:** `scripts/dosbox_x/m3c_watch.py 420 2 OUT` (take-off, four autopilots, then every plane every 2 s;
  the flag arguments are not used here): `out/m4a/orig1.txt`. `M3C_EARLY=1` samples from the first autopilot on
  (`out/m4a/orig2_early.txt`); that run ended with the save state `misn4a_su27` (both SU-27s pursuing the player,
  6 and 8.7 km out). `M3C_NOW=1` (new) samples at once, after `states.py load`.
- **Hits on the player:** `scripts/dosbox_x/player_hits.py STATE SECONDS PERIOD OUT` (new): logging breakpoints on the
  aircraft hit, kill and damage-spread stubs for the player only, and every PERIOD s the player's position, speed,
  climb and damage record; `PH_RAW=1` also dumps the object (80h bytes) and its flight block (180h bytes).
  `scripts/dosbox_x/shake_log.py` (new) logs the frame at the plane update (fires only now and then, see below).
- **Remake:** debugger autotest `m4a.txt` (`throttle 100`, `pull 120`, `gear`, four `autopilot` at the same frames as
  the original's keys, `actors` every 120 frames).

## The mission

From the campaign_check dump (`dumps2/MISN-4A.txt`): the player (F-16) and actor 0, `TEAM0` (Billy by default;
program 7: take off, then FOLLOW the player). Route: NAV 1, the INTERCEPT ZONE (area 1, -8000, -82000), NAV 1, back
to base. Area 1 holds two SU-27s (HAMMER #2, destroy the player; HAMMER #3 follows #2, then destroys); destroying
each activates a replacement (#4, #5). Four kills set flag 4 (program 2); without it, NAV 1 and the restricted area
send more SU-27s (programs 4, 5).

## What agrees

- The route: the third autopilot stops short of the intercept zone, about 7 km from the SU-27s, in both games; the
  player is within about 1 km of the original's at the same time.
- The SU-27s appear about 6 km out, lose speed in their turn (down to 80-150 m/s in the original) and open to 6-8.7 km
  before they close on the player from behind at about 400 m/s.
- Billy holds about 2.3-2.4 km behind the player, then engages the SU-27 leader when it reaches the player.
- The leader's attack (16h in the original, maneuver 22 in the remake) from about 2-2.7 km dead astern, with a
  missile.

## Fixed: the player's hit shake

Hands off, the original's player is hit by the SU-27's missile (damage spread over FUEL, LANDGEAR, BRAKES, GUN, RADAR:
30 of 139) and a gun round 0.1 s later (RUDDER, RADIO: 42 of 139), and its climb goes from +9.8 m/s to -19 m/s
within about 2 s and stays there (`player_hits.py misn4a_su27`, `out/m4a/orig_hits1.txt`): the nose ends 5 deg lower
(the frame's up row goes from (0, 0, 256) to (-1, 22, 255)) and about 3 deg round in heading. In the first run the
player kept going down and was gone at about 4.1 km, over high ground, about 35 s after the hit. The remake's player
took two missiles and eight gun rounds and flew on climbing.

The cause is GOG's plane update (Ghidra 488d:0368, listing seg087 loc_3E115; identical in both builds): after the
motion step, for the player, the player-hit byte (DS:1655, set by the aircraft hit handler ovr089, listing
loc_9DBE0) starts a 1 s timer (object +68h); each frame it runs, the frame at +2Ch turns by sign x timer degrees
about the pitch axis (611E:25E8: 1FE6 then, over 38h, the orthonormalise 2714) and then about the up axis (611E:2692:
23EB, then 281A), and the sign (+6Dh, +-1, read live: -1 before the first hit, flipping every frame) changes. The
turns alternate, but the frame is 8.8 integers and every product floors, so they do not cancel: the shake leaves the
nose several degrees off, and the hands-off jet keeps the new attitude. The orthonormalise also makes the short nose
of an autopilot jump full length again (read live: 256 after the hit).

The remake now does the same on the original's 8.8 frame (`SCJetpPlane::hitShake`, `SCMissFixed::Matrix::yaw`,
`orthoKeepUp`, `pitchOrtho`, `yawOrtho`; started by `SCMissionActorsPlayer::hasBeenHit`). Same autotest: the first
missile takes the climb from +12 to -4 m/s, the second to -23 m/s (original: -19 after its missile and gun round);
later gun hits steepen it, and the player flies into the ground at about 3.8 km, as the original's did.

The damage agrees too: the remake's first missile spreads 30 of 139 over the F-16's systems, as the original's did
(`SC_DAMAGE_LOG=1`), and neither player reaches the 50% kill threshold with the hits above.

## Left as is

- In the first original run, after the leader's attack, both SU-27s take Billy as their air target (game 75-77 s) and
  leave the player, whose fall then speeds up (8.4 km to 4.1 km in about 30 s) like a dead jet's. GOG's target choice
  (1632:011e, `GOG_AI_BEHAVIOURS.md` 2.1) skips an aircraft whose flight block has +96h bit 5 (dead or ejected) and
  otherwise scores the player far above Billy (assigned +25, current +15), so the switch most likely followed further
  hits that killed the player; that run was not instrumented. From the save state the player took only the missile
  and one round, stayed alive, and the SU-27s stayed on it. The remake's player, also alive, is lost to the dive
  into the high ground instead.
