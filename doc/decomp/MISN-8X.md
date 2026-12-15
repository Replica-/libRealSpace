# MISN-8X: the remake against GOG's original (2026-12-15, done: agrees)

MISN-8X replaces MISN-8B when the Sentry survives MISN-8A (GAPS 49). Same method as `MISN-6X.md`, keys of
`m3c_watch.py`. Original (own DOSBox-X, `out\dosbox_x4`, ports 5605 / 5606): `fight_log.py 30 200
out/m8x/fight1.txt` from the start, then a second run `M3C_EARLY=1 M3C_RESCAN=4 m3c_watch.py 150 2
out/m8x/orig1.txt` (ended at game 86 s on a debugger timeout). Remake: autotest `m8x.txt` (= `m8a.txt`),
`m8x_a.out`, `autotest_m8x.log`.

## The mission

Grand Canyon, as MISN-8A / 8B. Radar sites at five areas (their destroy programs deactivate each site's buildings and
count flag 3; 16 points win). The player (F-16) and Billy; the first press flies toward area 2 (-56000, 75000), on
the line of the 8A SA-2 sites.

## Agrees

- First press: both stop at the nav point's scene, original (-66610, 2465, 45218), remake (-66745, 2468, 45254).
- The scene's F-16R pair appears 7.8 km away in both and pursues the player (original 07h, remake maneuver 7),
  closing at the same rate (original 3.4 / 3.1 km at game 42 s, remake 3.8 / 4.3 km 20 s after its jump; both about
  2 km 33 s after the landing). The leader then attacks from 1-2 km (16h / 22).
- The SA-2 site at (-64400, 56100) fires at the passing player. Original run 1: one launch from an unnamed shooter
  (not an aircraft), its hit and the kill 5 s later. Remake: SA-2 from 4.8 km, FUSELAGE 70 then blast COCKPIT 54,
  killed at 84 s (about 41 s after the landing). In the original's second run the player still flew at game 86 s
  (SA-2 hits vary run to run, as in `MISN-8B.md`).
- Billy breaks on the pair in both (original Immelmann 05h at game 59 s).

## Not compared

- After the player's death: the remake's SA-2s then fire at Billy (10 launches), who dies later; the original runs
  ended first.
