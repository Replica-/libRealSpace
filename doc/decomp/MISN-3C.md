# MISN-3C: the remake against GOG's original (2026-12-13)

Same method as `MISN-3A.md` / `MISN-3B.md`, compared in game seconds.
- **Original:** `scripts/dosbox_x/m3c_watch.py 330 2 OUT 3 4 4000`: take-off, four autopilots, then every plane
  (position, running maneuver, leader, air target, follow fields, flags 0-5) every 2 s. It sets mission flag 3 = 4 once
  the player is within 4 km of the stockpile, which brings the MiG-29s (see below). Two runs: `out/m3c/orig2.txt`,
  `orig3.txt`. A hands-off run without the flag: `orig1_m2.txt` (`m2_watch.py`).
- **Remake:** debugger autotest `m3c_flag.txt` (`throttle 100`, `pull 120`, `gear`, four `autopilot`, `setflag 3,4`
  at frame 6300, `actors` every 120 frames), plus copies with the autopilot and flag shifted by 30 and 75 frames.
  New autotest command `setflag N,V`. MISN-3C has no friendly AI to lend a profile, so `takeoff` does nothing here.

## The mission

From the campaign_check dump (`dumps2/MISN-3C.txt`): the player (F-16) and actor 2, cast `TEAM0` (the wingman picked
at the briefing; program 7: take off, then FOLLOW the player). Route: NAV 1, the NUCLEAR STOCKPILE (area 3), NAV 2,
land. Area 3 holds two 40 mm guns, a dome, two NUC28 and four refinery targets, each adding to flag 3 when destroyed
(programs 12-15). Program 8 (area 3's update) activates MiG-29 #3 and MiG-29R #4 (FOLLOW #3, then destroy the
player) once flag 3 >= 4. Program 16 activates two MiG-21s at NAV 2 once flag 3 >= 12.

## Fixed: the wingman was missing

The original started straight into the mission casts **Billy** ("Primetime", pilot 1) for `TEAM0`: read live from
the wingman's pilot block (`scripts/dosbox_x/pilot_strings.py`). The remake's game state started with an empty
wingman name, so any mission loaded without the briefing (the debugger, campaign_check) had no wingman: actor 2 got
no profile and no plane. `GameState.wingman` now starts as `BILLY`. The briefing still sets it as before.

## What agrees

- The route. Hands off, the second autopilot stops about 13 km short of the stockpile and both games fly over it at
  about 4.5-5.5 km and keep going north; the later autopilots are refused. The original's player and the remake's
  are within about 1 km of each other at the same game time (`orig1_m2.txt` against `m3c_r2.log`).
- Billy holds the formation slot about 1.07 km behind the player after the jump, in both games.
- After the flag the MiGs come in head-on, pass, turn about (down to 120-150 m/s), then chase the player from behind
  at about 410 m/s (original) with the pursuit (07h), and the MiG-29R flies in formation on its leader.

## What differs

| | Original (2 runs, the same both times) | Remake (3 runs, the same all three times) |
|---|---|---|
| Billy behind the player | 1.07 km -> 2.37 km in 120 s -> 2.9 km at 180 s | 1.09 km -> 1.62 km in 120 s |
| MiG leader | closes to about 2.1 km at about 140 s (beside Billy), then split-S, zoom climb, drops back to 10-12 km | closes to 60-200 m at about 160 s, attacks (22h, gun) from 1.3 km |
| MiG-29R | takes Billy as its air target and attacks him at about 200 s | closes on the player to 280 m |
| Billy engages | at about 195-200 s (state 3, sub-state 3) the MiG-29R | at about 165 s: the tail-threat path, a 4 s break, then 15-21 km away |

The likely cause is the same as MISN-3B's open point: the wingman's slip. In the original Billy drops back about
10.7 m/s (3-4% of the leader's speed); in the remake about 4.4 m/s. With Billy 2.4 km back, the chasing MiG leader
meets Billy before it reaches the player and turns away. With Billy at 1.6 km, it passes him, Billy breaks on the
player's tail threat, and the MiG flies on to the player.

### Inside the formation step (2026-12-13, `form_probe.py 9F3E 80`, `out/m3c/probe3c.txt`)

Measured in the original after the second jump, against the remake's new `SC_FORM_LOG=1` print (the same numbers
per tick, from `SCAIBrain::formationGuidance`):
- The leader's frame nose is short in both games: 0.9448 (original) and 0.9486 (remake).
- **The slot is not the same.** In the original, 17cd:108f gives Billy a slot only about 345 m from the player,
  offset (236, -246, 45). Billy is 360-400 m behind that slot and still falling back: the catch-up (20 m/s cap) does
  not close the gap against the short nose. In the remake, Billy holds a slot about 1.07 km back, within 10-15 m.
  So the remake picks a different slot here. The original seems to use the close one while no enemy is active; MISN-3B
  saw the wide one (1000 m back, 280 m to the side) with enemies about. Next: read which slot 17cd:108f returns in
  this state and compare it with `formationSlot`.
- Caution: the probe's breakpoint slows the original while it samples (DS:322B 20.76 fps, 322F 12/256), so speeds
  read during probing are approximate.
