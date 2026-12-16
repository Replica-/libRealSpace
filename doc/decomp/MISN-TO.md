# Tactical Operations A2 to H1: the remake against GOG's original (2026-12-16)

GAPS item 63. A1 has its own page (`MISN-A1.md`). Every TO mission flown once in each game with the standard keys
(full throttle, pull, gear, autopilot at 40 / 55 / 70 / 85 s): original `start.py MISN-xx` (copies SCTO1.CFG over
the game copy's SC.CFG) and `m3c_watch.py 330 4 out/to/XX/orig1.txt`; remake autotest `mxx.txt` (= `m8x.txt`),
`mxx_a.out`, `autotest_mxx.log`. Original samples begin once the player is airborne (as in every base mission), so
the comparison is tied to the autopilot jumps. Speeds: original m/s, remake knots.

Five remake bugs came out of it (GAPS 64-68). The rows below are after the fixes (the 13 missions they touch were
run again).

| Mission | Player | Result |
|---|---|---|
| A2 | F-16 | Agrees after 64: stop "on the way" at (55000, 117000), arrival heading 180, now south as the original; the Mirage pair passes within 1 km, falls back 6-9 km; Billy breaks at about 165 s in both. |
| B1 | F-22B | Agrees after 67: jumps within 0.5 km; the A-10 pair 2.1-2.4 km at the stop, now 109-118 m/s (original 104-120); MiG-29 pair 10.7 km closing to 6-8 km. |
| B2 | F-16 | Agrees after 66: after the rendezvous both jump to Jackal Base, MiG pair 12-16 km closing to 1.5-4.8 km, then the second pair; Lyle shot down in both. |
| B3 | F-16 | Agrees: stop on the way, MiG pair 10-13 km closing to under 1 km behind the player; Billy separates 8-11 km and returns. |
| B4 | F-16 | Agrees: MiG pair 4.5-11 km at the stop, settling 2.5-4.5 km. |
| BW | F-16 | Agrees as B1 (original run short). |
| C1 | F-22B | Agrees: two F-4s 0.3-1.4 km right after the jump, the friendly SU-27 4-5 km; all fall behind the climbing player. |
| C2 | F-16 | Agrees: F-4 pair 2-4 km at the stop (original player killed at about 95 s). |
| C3 / CY | F-16 | Agree: SU-27 KODIAK as wingman, F-16 pair 6-10 km; in CY one F-16 flies off far in both. |
| C4 / CZ | F-22B / F-16 | Agree: escorts 1.6-4.4 km, the three C-130s at 96 m/s (remake 194 kt). |
| CW | F-16 | Agrees: as C1, F-4s 0.3-2.7 km, SU-27 5-7 km. |
| D1 / DW | F-22B / F-16 | Agree: the four Tornados 14-20 km at the stop, closing to 1-9 km. |
| D2 | F-16 | Agrees as far as the original ran (38 s): Tornado pair met at the stop. |
| E1 | F-16 | Remake after 64 heads north from its heading-0 stop; original run ended at 24 s. |
| E2 | F-16 | Agrees after 64: south from the heading-180 stop, F-18 pair 1.7-5.6 km. |
| E3 | F-16 | Agrees: four F-18s 5-10 km at the stop, closing to 1-3 km (original player killed at about 70 s). |
| E4 | F-16 | Agrees after 64 (north from heading 0); F-18 pair 1-3 km. The original's F-4s arrive at 155 s after an F-18 dies (program 8, flag 4 = kills); no F-18 died in the remake run. |
| F1 | F-16 | Agrees: stop on the way at the same point, four F-18s 1-7 km. |
| F2 | F-22B | Agrees on the edge (GAPS 68): third press stops 19-20 km short of the carrier, its CAP F-18 pair 18.8-20 km off in both. The original's fourth press (9 s after the arrival) jumps on to Patrol 3; the remake's at frame 5100 finds the nearer F-18 at 18402 by GOG's approximate length, under ENEMIES NEAR's 18520, one second earlier it jumps to the same point. Crashed 5 in 7 loads before 65. |
| F3 | F-16 | No nav points (empty MSGS): no jump in either, so not comparable for the player's climb (the original's run starts airborne); the deck F-18s chase and fall behind in both. |
| F4 / FX | F-16 | Agree: F-18 pair 3-6 km, one pair chases the hands-off player in both. |
| G1 | F-16 | Agrees: F-4 pair 16 km at the stop, closing to 2 km. |
| G2 | F-16 | Agrees: stop on the way at the same point, F-4 pair 10-16 km. |
| G3 | F-16 | Agrees: east from the heading-270 stop in both; the F-4 pair takes off from the ground 2.4-5.4 km away, climbs, falls 14-17 km behind and closes again. |
| H1 | F-16 | Original player crashed near the base before the first jump; the cruise missiles fly at 500 m, 230 m/s in both. |
