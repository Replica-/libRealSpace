# MISN-4B: the remake against GOG's original (2026-12-13)

Same method as `MISN-4A.md`: `m3c_watch.py 420 2 out/m4b/orig1.txt` (the debugger link dropped after about 250 s),
save state `misn4b_migs` (just after the fourth autopilot key, the first MiG-29 pair pursuing at 2-4 km),
`player_hits.py misn4b_migs ...` (`PH_PLANES=1`, new: every aircraft's distance and the angle of its velocity off the
line to the player), `attack_watch.py`, `round_dump.py` (new). Remake: autotest `m4b.txt` (the same as `m4a.txt`),
`SC_ROUNDLOG=1` (now also prints the range at firing and where the round passed, in the target's frame).

## The mission

Strike on the ENEMY BASE (area 2, -68000, -86000), ringed by four areas (3-6) whose MiG-29 pairs (HAMMER files, all
"destroy the player") are activated as the player comes near; each kill brings the next pair (programs 7-10).

## What agrees

- The route: one autopilot jump stops short (the remake's at -39 km, -62 km), and the player is at the same place as
  the original's at the same time within about 1.2 km.
- The area-5 MiG-29 pair pursues the player from 2-4 km; Billy engages it.
- The attack rhythm: in both games each attack (16h / 22) lasts its 4 s timer and opens with a 12-frame gun burst
  (`attack_watch.py`: gun frames 0 -> 12 within the first second, the timer then runs out), the next one 4-6 s
  later.
- The first pair is shot down by Billy in both, and the next pairs come.

## What differs: the gun hits

- Original (from the state): the attacking MiG closes to about 640 m dead astern (its velocity within 2-3 deg of the
  line to the player) and one burst hits six times (frames 3553-3559; FUSELAGE and LWING, 31-38 of 139). The hit
  shake then tips the hands-off player into a -34 m/s descent, and it later flies into the ground (terrain hit, kill).
- Remake: the first pair's bursts from 800-1200 m all miss; its first hits come from a later MiG at 425-432 m, after
  300 gun frames, and the player goes down at about 410 s. Rounds fired from 1200 m pass 15 m low, from 1070 m 10 m
  low, from 940 m 5 m low, from 800 m 6-10 m off to the side or above.

## The original's gun round (vtable 3032h, the MiG-29's)

Its update (vtable +14h, 58D5:1116): step = velocity (+2Ch, 24.8 m/s) x the frame step DS:3235, plus
random(2 x s) - s on each axis with s = the dword +40h (1/256 m); the position (+12h) moves by it (329d:010d) and the
distance flown (+38h) grows by the step's length. Dumped live after every move (`round_dump.py misn4b_migs`,
`out/m4b/rounds.txt`, 4391 steps):
- speed about 1050-1376 m/s at the start (muzzle plus the shooter's speed), falling steadily: 860-1150 at 400 m,
  640-930 at 800 m, 420-730 at 1200 m, 400-510 at 1600 m; no round flew more than about 1650 m;
- the vertical velocity falls about 10 m/s per second more than the drag alone would take: gravity;
- s grows each step, by 4 (55 at the muzzle, about 95 at 600 m, 150 at 1200 m) for one gun and by 11 for another.
- the frame step DS:3235 was 11-16/256 s in that fight (13.3 on average; the busy scene drew about 19 frames a
  second).

Its think (vtable +10h, 58D5:0F6A, read with `dis_gog.py`): the life timer +3Ch (starts at the TRCR life) loses
DS:322F and the round ends below 0; s (+40h, starts at the TRCR start jitter) grows by the dynamics' +6Eh, (end -
start) x step / life (4 a frame for the 20 mm's 0.2 -> 1.0 m over 2.0 s); the velocity step (58D5:0E4C) adds
(0, 0, DS:2D8F = -2508, -9.80 m/s^2) x step, then v += floor(v x -7/256) on each axis, once a frame whatever the
step. So the speed falls linearly with the distance flown, by 7/256 / step a metre (0.53 at 13.3/256 s: the dump's
1376 -> 730 m/s over 1200 m). The 20 mm's TRCR INFO: muzzle 900 m/s +- 40, shooter's speed added, start jitter
0.20 m, end 1.0 m, life 2.0 s, damage 5.

The remake's rounds (`GunSimulatedObject::ComputeTrajectory`) fell under a made-up gravity and drag (weight 0.2,
`DRAG_COEFFICIENT`, `CROSS_SECTIONAL_AREA`), lived 10 x the weapon's effective range (about 15 km) and did not
scatter, so they kept their speed: a burst from 1200 m reached the player still fast but 15 m low.

## Ported: the round's flight

A round whose object has a TRCR INFO now flies the think and move above: the life timer, the growing scatter
(random +-s per axis each tick), gravity, and the 7/256 drag taken `GameTimer::ORIGINAL_FPS /
ORIGINAL_CLOCK_RATE` = 22.5 times a game second (the original's average frame, as for the other per-frame amounts;
a speed loss of 0.62 a metre against the busy fight's 0.53). An expired round tests no hit, and
`ComputeTrajectoryUntilGround` stops at its end.

The remake's MISN-4B again (`m4b.txt`, `SC_ROUNDLOG=1`): the MiG's rounds from 750 m and more now fall short and
spread (they end 10-500 m behind the player), and its hits come from 400-760 m (before: 425 m and closer); 23 hits
against 16, the player down at 233 s against about 410 s. Rounds fired from 590-680 m still pass 7-13 m low.

## The low passes are the flight, not the aim

`SC_ROUNDLOG` now also prints, at the shot, the MiG's nose and the round's velocity relative to the player in
degrees above the line of sight, the MiG's climb relative to the player's, and the flight time at the closest pass.
In the remake's MISN-4B: nose +0.00, round -0.05 to -0.15 deg, relative climb within 0.4 m/s. So the snap
(1499:0839, the nose set on the line of sight within the 7 deg window, no lead, as GOG's attack does) puts the
burst exactly on the player. The drop is about 1.5 x half g t^2 (-13 m at 1.29 s against -8.2; -8 at 0.94 s against
-4.3; -3 at 0.66 s against -2.1). The rest comes from the drag acting on the whole velocity, the shooter's included:
both aircraft climb about 10 m/s here, and the round loses that climb at e^-0.6 a second while the player keeps it,
about 0.31 x 10 x t^2 more (5 m at 1.3 s). GOG's velocity step does the same (per axis, on the full velocity).

So with GOG's rounds and GOG's aim, a hit from 640 m needs the right geometry: no common climb, or the shooter
climbing slightly on the player. A 2-3 deg climb relative to the player (15-20 m/s at 400 m/s) lifts the burst
15-20 m at 1.1 s. The original's six hits from 640 m came from one burst whose geometry was not logged (`PH_PLANES`
gives the angle off the line, not its sign). Nothing in the code is left to fix here. To compare further: log the
shooter's relative climb at the original's bursts (the round dump's start velocity against the player's flight
block velocity).
