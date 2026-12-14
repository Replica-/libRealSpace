# MISN-8B: the remake against GOG's original (2026-12-15, done: agrees)

Same method as `MISN-8A.md`, with the keys of `m3c_watch.py` (throttle, pull, gear, autopilot at 40, 55, 70, 85 s).
Original (second DOSBox-X, `DBX_WORK` absolute): `fight_log.py 30 200 out/m8b/fight1.txt` from the start; then
`fly_save.py 92 misn8b_jump4` (a state 7 s after the fourth press) and, each from that state,
`player_hits.py misn8b_jump4 200 3 out/m8b/hits1.txt` (`PH_PLANES=1`), `M3C_NOW=1 m3c_watch.py 150 3
out/m8b/orig2.txt` and `sam8a/misstrack.py 230 out/m8b/miss1.txt` (every missile). Remake: autotest `m8b.txt` (=
`m8a.txt`), `m8b_a.out`.

## The mission

Grand Canyon, the same world as MISN-8A. The player (F-16) and Billy; four autopilot presses. The fourth lands by
an F-18 pair (cast F-18 / F-18r) placed about 9.6 km ahead and coming the other way; two SA-2 sites
(STASAMLN, about (33000, 1300, -16750)) lie on the line the hands-off player then flies.

## Agrees

- Fourth landing: original (24925, 3681, -26367) 3.3 s after the state, remake (24709, 3678, -27104) at 93 s.
- The F-18s come head-on at the player (original: pursuit 07h / attack 16h on the player from 9.6 km; remake:
  maneuver 7 / 22 from 10 km) and pass at about 20 s; at the pass both pairs change their air target to Billy.
- After the pass both pairs bleed speed in the turn back: original wingman 53-56 m/s for about 10 s (leader 77-87,
  in the slow-speed recovery 0Fh), remake wingman 56-62 m/s (leader 123-138). Both wingmen then gain about 100 m/s
  in 2-3 s (original 106 -> 200, remake 101 -> 217; cause not read), and both pairs
  close on the player from behind at about 75 m/s (original 10.6 -> 3.0 km in 100 s, remake 7.3 -> 0.3 km in 95 s).
- SA-2s: in both games the two sites fire in pairs about every 10 s at the player as it passes (original 7 seen in
  230 s, remake 8), and each F-18 pair fires two Sidewinders in the same window (remake: at Billy, 3.7 and 5.4 km,
  both missed). Original closest SA-2 pass 93 m (no hit in that run); remake one burst at 50 m (fuse 50), COCKPIT
  36, the player lives.

## Differences seen, not chased

- The remake's F-18 leader turns back faster (minimum 123 m/s against 77) and accelerates at about 8 m/s^2
  against the original's 4.3, so the pair's farthest point after the pass is 7.3 km (original 10.6-10.7 km in two
  runs from the state). The pass geometry decides the turn; the wingmen match.
- Run to run the original varies: in the run from the start (fight1) an F-18 locked the player (one launch of
  274 attempts), its hit came 9.3 s later and a second hit 15 s after that killed the player; in the three runs
  from the state no hit reached the player in 200 s. The remake's hands-off player lives to the end (later gun hits
  from the F-18s at 455-460 s, after the original's windows).
