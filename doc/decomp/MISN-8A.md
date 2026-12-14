# MISN-8A: the remake against GOG's original (2026-12-15)

Same method as `MISN-6A.md`. Original (second DOSBox-X: `DBX_WORK` must be an absolute path):
`fight_log.py 30 150 out/m8a/fight1.txt`, `M3C_EARLY=1 m3c_watch.py 200 3 out/m8a/orig1.txt`,
`M3C_EARLY=1 M3C_RESCAN=4 m3c_watch.py 120 3 out/m8a/orig2.txt` (a plane scan every 4 s), `part_log.py 25 70
out/m8a/parts2.txt` (part activations / deactivations / destructions and their callers). Remake: autotest `m8a.txt`
(= `m7c.txt`), `m8a_a.out` (before), `m8a_b.out` (after).

## Agrees

- First autopilot press: both stop in the NAV 1 scene 30 km short of it (original (-66477, 2471, 45600), remake
  (-66789, 2466, 45134)), where the scene has just placed an F-16A and an F-16 on the nav point.
- Second press: both land by the F-16R pair (original (-37540, 3673, 21473), remake (-37845, 3682, 22511)), which
  the scene places about 3 km above and behind the player. The leader dives on the hands-off player and attacks from
  2.4 km about 24 s after the landing (original 16h attack at 2385 m, remake launch at 2417 m); one Sidewinder kills
  the player about 30 s after the landing (original: hit, kill call 0.2 s later, the wreck falls about 23 s into the
  canyon; remake: FUSELAGE + blast COCKPIT at 93.6 s). The F-16Rs then turn on Billy in both.

## Fixed: the autopilot leaves the scene behind

After the second press the original no longer has the first scene's F-16A and F-16; the remake kept both chasing
the player from 56 km for the rest of the flight. `part_log.py` shows the original deactivating them (sub_5242A,
5c6a:15ee) together with the scene's NULL marker within 20 ms of the key, called from overlay 6 +0452 (the
autopilot, listing sub_7A054). There, once the run is allowed (5c6a:3c11), the nav point's scene (sub_53236) is
compared with the current scene (mission +50h, written every update from sub_532EA); when they differ every object
is walked (+0404..0499) and each part passing overlay 116's test (+0000) is deactivated: an object (+52h), a home
area (+1Dh), and not in the autopilot flight (+39h bit 20h, JOIN_PLAYER_TEAM 0xB8: the remake's friendlies). The
first press does the same to the zone 0 runway marker (NULL#17) in both games now.

Overlay far calls hold block index x 8 in the file (03D0h = CODE_122) and are relocated at load; they were read
live (`ovl6_live.py` in the session scratchpad: stop at 5c6a:15ee, dump the caller's segment).

A scene that becomes current again spawns its cast members that have no object (sub_530FF -> sub_51EDC, on every
activation): `SCMissionScene::activate` now spawns the cast each time, and an actor spawned before starts again
from its creation state (`respawnActor`).

Not ported: overlay 116's other case (flag DS:165B, a team member found by +32h) and the walk's removal of partless
objects (+4 flags 20h without 01h).

## Found on the way: the out-of-scene range is the haze table

GOG's per-part update sub_52AC6 (5c6a:21ac) runs, for a part whose scene was left (+39h bit 08h, set by sub_5317A
only for parts with a fourth program, +4Eh), that program every update, and deactivates the part once it is farther
from the player than `DS:51F0 << 8`. DS:51F0 is +76h of the world shading block at DS:517A (filled by overlay 61
from the palette file: INFO, PALT, SKYC, BLWH, RANG, TABL); FUN_394b_0221, called by the renderer with the camera's
height above the ground in metres, sets +72h / +76h to the first and last of the 32 entries of the D_HZ row
AGL >> 15 (clamped to 19), so in flight always row 0. D_HZ is in the fade file named by TABL: PALFADE.IFF row 0 =
1247 .. 3959, CANYNFAD.IFF row 0 = 182 .. 5818 (read live: MISN-1A 3959, MISN-8A 5818, unchanged by CPU speed or
the climb). No mission gives a fourth program to any part but the player, who is only in the global scene, so this rule never acts (GAPS item 34).
