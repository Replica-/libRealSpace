# MISN-12A: the remake against GOG's original (2026-12-15, fixed: the wingman's break)

Same keys as `MISN-8B.md` (m3c_watch.py's: throttle, pull, gear, autopilot at 40, 55, 70, 85 s). Original (second
DOSBox-X, `DBX_WORK` absolute): `fight_log.py 30 220 out/m12a/fight1.txt` and `M3C_EARLY=1 m3c_watch.py 230 3
out/m12a/orig1.txt` from the start; `fly_save.py 63 misn12a_jump2` (after the second press), then from that state
`PH_PLANES=1 player_hits.py misn12a_jump2 200 3 out/m12a/hits1.txt`, `six_watch.py 70 out/m12a/six1.txt` and
`pursuit_geo.py misn12a_jump2 50 out/m12a/pgeo1.txt` (new: GOG's pursuit-tick geometry and six mark). Remake:
autotest `m12a.txt` (= `m8a.txt`), `m12a_a.out` (before the fix), `m12a_b.out` (after), `SC_ROUNDLOG=1`.

## The mission

The player (F-16) and Billy; Goons (TWPGOON pilots, SU-27s) and a Learjet. The first press flies to Nav 1
(-50000, 4000, 20000); the second stops in the zone 5 scene, which places two Goons: TWPGOON#8 at offset (6000,
1000, -1000), about 6 km to the right and 1 km up, and TWPGOONA#3 at (3000, 3000, -10000), 10 km out.

## Agrees

- The second jump: remake (-101222, 2605, -98201), original (-101719, 2635, -99359) at its first sample.
- The near Goon's approach, in the player's frame (behind / right / up): original 1989 / 1177 / 466 -> 1313 / 13 /
  163 -> 1012 / -57 / 107 m, remake 2018 / 1246 / 530 -> 1332 / -31 / 352 -> 904 / -89 / 144 m, both about 32 s
  from the jump to 1 km.
- The six mark: GOG's pursuit tick (16e0:00b7..0100: team FFh, target the player, distance < 4E39 = 1400, |bearing|
  and |heading difference| < 30) first marks at 1392 m in the original (`pursuit_geo.py`), at 1410 -> under 1400 in
  the remake; Billy calls 10h and engages in the same frame in both (`six_watch.py`). The geometry globals agree
  (bearing 0-9, heading difference 94 -> 4 over the approach).
- Gun range 1400 (DS:4E39 = 0578h, read live), the attack / pursuit alternation (attack about 4.3 s, pursuit about 2
  s in the original; 4 / 2 s in the remake).

## Differed, fixed: the wingman's break

Billy's engagement starts with a 4 s break (1911:090e state 1, maneuver 14h). The original's Billy breaks outward,
away from the Goon (its offset from the Goon's track 550 -> 831 -> 995 m), crosses about 880 m behind it and settles
about 1 km behind it, outside the Goon's 140 deg view (1632:035e, a pilot below level 2). The Goon stays on the
player for more than a minute, closes from 1000 m to 500 m, and its gun hits from about 500-650 m (8 rounds, 36 %
damage); the hit shake tips the hands-off player into a -29 m/s descent and it flies into the ground. The remake's
Billy broke toward the Goon (522 -> 445 -> 202 m), crossed 200-360 m behind it and came back inside its view (bearing
136); the Goon's next target choice (1632:011e: +50 for an aircraft pointing at it) took Billy, and right after a
pursuit the split-S won (6:6), so after two bursts from 770-990 m (all low) the Goon left the player.

GOG's break (1911:0a88, read with `dis_gog.py`): the leader's (+132h) heading turned 90 deg, flipped when more than
90 deg from leader -> me (+D2h position minus +132h's). GOG_AI_BEHAVIOURS.md had "leader -> me turned 90 deg,
flipped toward the target", which the remake ported. Ported as GOG has it (`gogWingmanEngaged` case 1). Now the
remake's Goon stays on the player, bursts from 676, 578 and 483 m (rounds within 3-14 m, one hit at 578 m), Billy
kills it, and the hands-off player later flies into the ground, as in the original.
