# MISN-6X: the remake against GOG's original (2026-12-15, done: agrees)

MISN-6X replaces MISN-6B when the Sentry survives MISN-6A (GAPS 49). Same method as `MISN-8B.md`, keys of
`m3c_watch.py` (throttle, pull, gear, autopilot at 40, 55, 70, 85 s). Original (own DOSBox-X, `DBX_WORK =
out\dosbox_x4`, ports 5605 / 5606): `M3C_EARLY=1 M3C_RESCAN=4 m3c_watch.py 400 3 out/m6x/orig1.txt` (ended at game
105 s on a debugger timeout), `fight_log.py 30 150 out/m6x/fight1.txt` from the start, then `fly_save.py 65
misn6x_guns` and, from that state, `player_hits.py misn6x_guns 120 2 out/m6x/hits1.txt` and `sam8a/misstrack.py 70
out/m6x/miss1.txt`. Remake: autotest `m6x.txt` (= `m6a.txt`), `m6x_a.out`; `SC_ROUNDLOG=1` run `m6x_r.out`.

## The mission

Two tank groups (Tank One at (-122000, -62000) with two ZSU-23s and two A-10s on the ground, Tank Two at (54000,
122000) with a mobile SAM). A Sentry with an F-15 pair (scene 2) sits on the line to Tank One; an F-15R patrols, and
two F-16 pairs (area 4) guard home. The player (F-16) and Billy.

## Agrees

- The first press stops in the Sentry scene, 40 km short of Tank One: original (-125777, 4059, -24391) 2 s after the
  landing, remake (-126114, 4037, -22451) at the landing. The later presses do nothing in both (enemies near).
- The F-15 pair dives from about 10 km above and behind in pursuit (original 07h, remake maneuver 7), closes to about
  2 km some 26 s after the landing (original game 50 s, remake 69-73 s), then attacks from behind (16h / 22).
- Billy breaks to engage the F-15s about 30 s after the landing in both, and fires on one later.
- Sidewinders from behind miss in both: the original's first (872A) leaves about 600 m to the side and 2.2 km
  behind, never closes the gap and passes 712 m off; the remake's first does the same (seeker lost at 692 m, 45 deg
  off the nose).

## Differences seen, not chased

- Outcome: the original's second Sidewinder (8286, from 3 km and 500 m to the side) closes and hits the FUSELAGE
  (34200), the next missile hit (31170) kills the player about 25 s later. The remake's F-15 fires three Sidewinders
  12 s apart (the original two, 26 s apart); they pass at 692 m, 136 m and 34 m (fuse 10 m), and the leader's gun
  pass from 1100 m to 100 m dead astern lands four 14-point hits (RWING, FUSELAGE, RELAVE x2); the hands-off player
  lives. One run each; the launch geometries differ by the pair's slightly different pursuit.
- The remake's F-15 rounds pass 1-6 m right and 1-12 m low of the player at 400-1100 m (`SC_ROUNDLOG`): the round
  leaves the gun's HPTS point while the aim (gunPredict, loc_4D770) is taken from the aircraft's centre. GOG does
  the same (checked 2026-12-15): loc_4D770 takes the range as the target object's +12h position minus the shooter
  object's +12h (both centres) and the round's velocity as nose x muzzle (+7Ch) + the shooter's velocity (vtable
  +4Ch) - the target's, with no station offset; the AI caller sub_6469 (0.883, confirmed) passes the two objects
  as they are. The round's start at the station's HPTS point is sub_3E744 +EC5. So the offset is the original's.
