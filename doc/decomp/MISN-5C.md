# MISN-5C: the remake against GOG's original (2026-12-14, in progress)

Same method as `MISN-4C.md`. Original: `m3c_watch.py 600 2 out/m5c/orig1.txt` (the game stopped advancing at frame
3059, about 30 s into sampling), `M3C_EARLY=1 m3c_watch.py 150 2 out/m5c/orig2_early.txt` (samples through the
autopilot jumps), `runin_log.py 48 40 out/m5c/spawn1.txt` (the force sum of every aircraft from before the second
autopilot press, so from the Mirages' spawn on), `parts_dump.py` (new: every mission part's id, side and +39h flags).
Remake: autotest `m5c.txt` (= `m5b.txt`), `SC_FORCELOG` / `SC_PILOTLOG=MIRAGEA`.

## The mission

Egypt. The player (F-16) and Billy (TEAM0, takes off and follows) from Strike Base; route NAV 1 (area 2, -25000,
-10000), the Libyan fort (area 1, -96000, 90000), back. Two Mirages (MIRAGEA level 2, MIRAGER level 0, as in the
original) spawn relative to the player when the area-3 scene on the way to the fort starts; four MiG-21s and the
fort's guns further on.

## Fixed: the autopilot stopped 19 km short of NAV 1 and never moved again

- Original: the first jump lands on NAV 1 (-24956, -10032); the second heads for the fort and stops at
  (-52488, 28407), where the Mirage scene starts and the Mirages appear; the next presses do nothing.
- Remake (before): the first jump stopped at (-9316, -21647), on entering the NAV 1 area, "reached 0", and the next
  three presses jumped 0 m. The player flew on hands-off for 560 s and nothing was ever activated.
- Cause: the jump counts the stop scene's live enemies (GOG sub_AA4BD). A scene's cast entry is the part's
  **position in the PART chunk**: sub_AA4BD and the scene's activation sub_530FF look parts up with sub_52D45 (base +
  n x 55h), while the programs' part arguments go through sub_52DDB, which searches the part's byte +1Bh, the file's
  first PART field (the cast index, the remake's actor id). In most missions the two agree. In MISN-5C they do not:
  read live, parts 14 and 15 are a TRUCK and a ZSU-23 on side 0 (ids 9 and 8), and the remake's actors #14 / #15 are
  two enemy 40 mm guns at the fort. `SCMissionScene::spawnCast` already resolved positions; the autopilot's count
  read the entries as actor ids. Fixed in `SCStrike` (the count resolves position -> part -> actor).
- Remake now: first jump (-24852, -10110), second stops at the Mirage scene (-51504, 26501).
- GOG's count also skips a member with bit 2 of +39h set (set by the AI order code on its order's target part,
  sub_54274) and counts an active destroyed one; neither matters here.

## Differs: the Mirages' first turn (open)

Both spawn about 1.0-1.3 km ahead of and 1.4-2 km to the right of the player at 190 m/s (part speed), heading 30 deg
right of the player.
- Original (`spawn1.txt`): MIRAGEA at full throttle pulls at 0.60-0.71 s and 1.37-1.57 s, then continuously from
  1.92 s to 4.11 s (alpha command 20 -> 30 deg, lift about 640 kN, drag 270-370 kN); 8 s after the spawn both Mirages
  are 1.1-1.5 km behind the player at 140-160 m/s and fall back to 3-4 km; the player is not hit in 96 s.
  (That run's outcome is one of several: see "The missile kill" below.)
- Remake: MIRAGEA's first two pulls match (0.55-0.66 s, 1.48-1.60 s), then it keeps hunting (0.12 s pulls every
  0.7 s, bank swinging 30-120 deg with full roll stick each way), flies an intercept at 197-238 m/s to 0.5 km, and
  MIRAGER, 1.4-2.5 km behind, kills the player with its second Sidewinder at 84.5 s.
- The roll law and the Mirage's numbers are GOG's (read live: max 230 deg/s, limit 460 deg/s^2, gain 1). The
  original's roll rate (flight +08h) shows why it settles: its second swing ends about 19 deg past the 70 deg bank
  target, inside the +-(10..30) band, so the bank creeps back at the +2 stick's 29 deg/s and the rate is exactly 0
  once the pull starts; the remake's ends 34 deg past (full stick again). At 1.37 s GOG's stick goes from full left
  straight to +2, so the bank target itself changed there (the turn-angle state moving as the heading came round).
  A bank-hold model alone (any frame step 0.039-0.06 s) never settles: the target's evolution is the part to compare
  next (turn angle 4E8F, pitch target, bank target per frame in both games).
- `ctl_log.py` (new: the controller globals 4E87-4E8F at 13fc:0323 for every AI, every frame; `out/m5c/ctl1.txt`):
  GOG's MIRAGEA turn angle starts at 73 and runs down to 0 in 4.3 s; its bank goes 0 -> 116 (0.97 s) -> 55 (1.65 s)
  -> 69-77 held (from 2.2 s) while it pulls. 4E8D equals 4E8B in the turn path (0373 keeps its bank target inside).
- **Fixed on the way: the attitude turned every other tick.** `SCJetpPlane`'s GOG rotation (MISN-5B) summed the
  ticks' angles until one original frame (1.098 / 24.75 s) had passed and then reset the time to 0, so with 10/256 s
  ticks it turned only every second tick, 12.8 times a game second against GOG's 22.5, and the bank hold read a
  stale bank every other tick. The time over a frame is now carried (7 ticks in 8). MISN-5B's MiG still turns 16.9
  deg/s after the pass (18 before; original 13-20). The Mirage still hunts (16 <-> 123 deg): its back-swing rolls
  at about 200 deg/s where GOG's peaks near 150, and ends 54 deg past the target.
- **The bank the controller reads (item 25, fixed).** The controller's bank is 611e:2bb9 on the object's 24.8 rows
  (13fc:012e -> 4E8B): w = (nose.y, -nose.x, 0), x = (up . w >> 8) x 256 / |w| (|w| a floored root, the division
  truncated), bank = 90 - acos(x) from the 257-word table at 67B7:0169 (floor of acos(i/256) in 24.8, five entries
  one higher), 180 - entry for x < 0, mirrored when up.z < 0. Close to 90 deg one index step is 2-5 deg, and GOG's
  bank reads 81 -> 97 and 97 -> 79 as the Mirage rolls through (`ctl_log.py`, which now also logs the flight
  block's roll rate at the force sum: `out/m5c/ctl2.txt`). `SCPilot::gogBank` reproduces it from the remake's
  matrix; with the continuous angle the back-swing ran past the 30 deg band every time. The remake's Mirage now goes
  0 -> 123 -> 33 -> 98 -> 70 and holds 70-72 from 3.7 s (GOG 0 -> 120 -> 57 -> 73, from 2.3 s). `SC_CTLLOG=NAME`
  prints the remake's controller every tick in the same terms.

## The missile kill (agrees)

Three original flights, with `fight_log.py` (AI launches at 167c:0c0d, after 3922:10fe has launched; the hit and kill
handler stubs) and `player_hits.py` from the `misn5c_mirages` state (`fly_save.py 61`, after the second autopilot):
- run 1 (`fight_log.py`'s first try, `out/dosbox_x/bplog.txt` then): one launch, the hit 4.0 s later and the kill
  handler in the same frame; the wreck reached the ground 25 s later;
- run 2 (`out/m5c/fight1.txt`): one launch by a Mirage at its clock 68.0, three hits 4.6 s later, no kill in the
  next 50 s;
- run 3 (`out/m5c/hits1.txt`): a direct COCKPIT hit (amount 35168) took the pilot slot (PLAYER 5/5) and the kill
  handler ran at once, 36 of 139.
The remake's MIRAGER Sidewinder from 1641 m hits 6.5 s after launch (FUSELAGE 34, blast COCKPIT 40) and kills at
once. Nothing to fix: the earlier "not hit in 96 s" was run 2's kind of outcome.
