# MISN-9A: the remake against GOG's original (2026-12-15, done: agrees)

Same keys as `MISN-8B.md`. Original: `fight_log.py 30 220 out/m9a/fight1.txt` from the start; `fly_save.py 63
misn9a_jump2` (after the second press), then from that state `player_hits.py misn9a_jump2 150 2
out/m9a/hits1.txt` and `M3C_NOW=1 m3c_watch.py 40 3 out/m9a/orig2.txt`. Remake: autotest `m9a.txt` (= `m8a.txt`),
`m9a_a.out`, `m9a_autotest.log`.

## The mission

Germany. The player (F-16, rocket pods) and Billy; four Tornados flown by BRIT pilots (two in the Nav 2 scene, two
at the bridge), ZSU-23s and Abrams at the bridge.

## Agrees

- First press onto Nav 1 (0, 3373, 30000) in both; the second stops in the Nav 2 scene, which places the Tornado
  pair at (64608, 4917, 5677) and (64781, 4917, 6146) in the remake and (64600, 4804, 5663) / (64769, 4869,
  6143) at the original's first sample: the same points, about 1 km above the player and 1.4 km away.
- The Tornados attack the hands-off player at once; one launches an AIM-9M (SWINDERM) about 25 s after the jump
  (remake from 2.6 km, hit at 84.8 s; original launch at 128.9 s on its own clock, hit 8 s later).
- From the state the original's first missile kills the player as the remake's does: a FUSELAGE hit, then the
  blast on the COCKPIT, then the kill (remake: FUSELAGE 70, blast COCKPIT 54). In the run from the start the
  original's player lived through two hits and died at the third (33 s after the first launch): run-to-run
  variation, as in MISN-6C.
- The other Tornado then kills Billy with a missile (original 188 s on its clock, remake 150 s).

## Seen on the way (not a gap)

Once the player is dead the remake stops the AI and the Tornados glide down with throttle 0, one through the
ground (-768 m). The original ends the flight there, so nothing plays on.
