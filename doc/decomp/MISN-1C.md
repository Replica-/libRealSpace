# MISN-1C: the remake against GOG's original (2026-12-15, GAPS item 48: Stern's stale wander segment fixed)

"Mission Three -- Commandeering Weapons", Mauritania. The player (F-16) and Stern take off; the first autopilot
press jumps to the intercept, where a MiG-21R pair attacks; Stern's order goes FOLLOW (player) -> DEFEND (player).
The C-130 escort (it only takes off when the player reaches nav 3) was timed in both games on 2026-12-10 (GAPS item
6: same route, under 1%), so this note covers the MiG fight.

Keys as `MISN-8B.md`. Original: `M3C_EARLY=1 m3c_watch.py 330 3 out/m1c/orig1.txt`; `fight_log.py 180 240
out/m1c/fight1.txt` (another run). Remake: autotest `m1c.txt` (= `m8a.txt`), `m1c_a.out` (before the fix),
`m1c_b.out` / `m1c_b_autotest.log`.

## Agrees

- The jump lands the player at the intercept (original (-94047, 51213), remake (-93991, 50752)) with the MiG pair
  close; "Hawk: Bandits inbound. Break and attack."
- The hands-off player's track: original z 117841 at game 244 s, 6796 m, 354.6 m/s; remake z 118177 at 245 s,
  6876 m, 692 kt (356 m/s).
- Both MiGs pursue the player (07h); after the merge they fall 4-8 km back, then catch up. One sits on the player's
  tail: original 0.3-0.75 km attacking (16h) from game 230 s; remake MIG-21R#4 0.1-0.8 km from about 210 s, gunning
  (53 attack starts). Neither game kills the hands-off player: the original's fight log has no hit from 181 to 420
  s, the remake's player takes two 14-point fuselage hits at 429 and 453 s.
- The second MiG tangles with Stern early (original 90E6: split-S 06h at 53 s, climb-out 0Eh at 66 s; remake #3:
  split-S, zoom climb and 8 pursuits of Stern around 77 s), then goes back after the player.
- Stern pursues a MiG throughout (original 90E6 from 16 km closing to 4 km, attack 16h at 244 s; remake MIG-21R#3,
  242 pursuits and 9 attacks).

## Fixed: the wander segment kept through the formation (GAPS item 48)

Right after his take-off the remake's Stern (no order yet) started a 30 s wander segment; the FOLLOW order then flew
the formation without clearing it, and when the order became DEFEND the selector (now ticking a running maneuver, as
GOG's 1521:0d92, GAPS item 47) flew the stale segment south toward (-92241, -110089), away from the MiGs, for its
remaining 30 s; once more than 30 km from the player the DEFEND order's 2 s legs never caught the faster player, and
Stern never came back (80 km away at the end). The original's Stern flies the navigate maneuver after take-off and
shows "none" (pilot+0D = 0) once in formation (form 1). Now `followAllyExec` drops a running behaviour when it flies
the formation; Stern engages from the DEFEND order's start. (Before item 47 the selector's cancel-everything hid it.)

## Differences seen, not chased

- The second MiG's distance to the player: original 90E6 caught up to 1.0-1.7 km at 188-202 s and dropped back to
  2.4-6.4 km with Stern on it; the remake's #3 stays 6-22 km back with Stern 3-6 km behind it. Run to run chaos as in
  the other missions' second aircraft.
