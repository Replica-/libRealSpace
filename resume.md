# Resume notes (2026-12-18)

Where the work stands and what to pick up next. The full record of findings is in
[doc/decomp/GAPS.md](doc/decomp/GAPS.md). Items 1-73 are closed and none is open.

## Recent work (newest first)

| Commit | What |
|---|---|
| 087402b | GAPS 73: Mavericks miss in the original too. Tested live in MISN-3A, so the game is unchanged. |
| 09a3310 | Mission bot: aims its own gun and missiles, and flies its own attack runs on ground targets. |
| 62eb08e | GAPS 72: the combat AI measures its height from the terrain block's AVG height (GOG 4E91). |
| 8c9967f | GAPS 71 tested live: the original's MiG-21 also flies into the ground after a split-S. |
| ac93634 | Debugger mission bot: autotest `bot` flies a whole mission for the player. |
| 4559e81 | GAPS 71: the split-S and attitude rounding follow GOG. |
| fd1d1f6 | GAPS 70: in MISN-1A a MiG rams the C-130 because of GOG's target choice. Adds C-130 test tools. |
| b20ee15 | GAPS 69: the AI reads its bank with this frame's roll already applied. |
| 328a96f | Outside views no longer wobble. |
| 52b64c3 | Game-flow sprites play their hover animation (the sleeping woman in the tent). |
| 2762b5d | The HUD pitch ladder and flight path marker are drawn in flight, and the RAWS rings dim. |

## GAPS 73: Mavericks (just closed)

- **Steering:** MISS steering uses integer maths (`SCMissFixed.h`, GOG sub_42738). For the AGM-65D the
  turn limit is 0.39° a step. The sine table steps in quarter degrees, so that turn rounds to nothing.
  The missile steers only in its first few seconds, then flies straight on.
- **Original, live:** a Maverick fired at a ZSU-23 from 3.5 km started 3.6° off. It was 44° off at
  610 m and missed. One fired from 5.8 km drifted from 0.2° to 5° in 5 s.
- **Only difference:** the remake's missile drops its target past 25° off, but GOG's keeps it. Neither
  missile turns toward the target by then, so it doesn't change the miss.
- **Consequence for the bot:** a Maverick hits only if launched close in, flying straight at the
  target. Rockets, bombs and the gun are better ground weapons.

## Bot follows the objectives (done 2026-12-18)

The bot (`DebugStrike.cpp`, `botObjective` / `botTick`) now stays where the mission is:
- In a nav point's scene it stays while the scene's hostile cast lives: it fights hostile aircraft
  (also any within 40 km, in any scene), strikes ground ones while it has a ground store, and waits
  30 s for cast still to appear. After each jump into a new scene it looks around for 20 s.
- It keeps at a live strike target within 15 km (an attack run leaves the target's scene, which
  re-allowed the autopilot), and waits 1.5 s after a jump before deciding (the new scene comes late).
- With stores left and nothing to hit, it flies the nav point's area (ATTACK AREA, not FLY TO WP:
  with no speed spot that order put the jet at NaN through the pilot autopilot's divide).

Bot scores (20 game min), before -> after: 1A 588 -> 588 won; 2A 0 -> 637 **won** (the Learjet's
script now runs before the bot leaves); 3A 63 -> 287; 3B 0 -> 212; 4A 538 -> 662 won; 3C 14 -> 14;
8B 212 -> 237 (30 min); 5A won in 5 of 7 runs (fight outcome varies run to run).

Left: 3A / 3C / 3B are not won (Mavericks miss, GAPS 73; 3C needs the depot); 7A / 8A / 12B fights can
outlast 20-30 min (12B's enemies respawn).

## MISN-12B landing hang (fixed 2026-12-18)

The bot's 12B "hang" was the player shot down on the automatic landing's glide path. Three things:
- The landing flies the jet on rails (kinematic mode), commanded only while the player lives, so the
  wreck stayed on the glide path for ever. `SCPlane::simulateKinematic` now drops the rails once the
  aircraft is killed; the wreck keeps their velocity and falls.
- With the landing's gear down it then came to rest on the runway as "landed". The player's wreck now
  always crashes on ground contact (SCJetpPlane, and SCJdynPlane on a runway). AI wrecks keep their own
  touchdown test (it already fails them; routing them through the crash branch changed MISN-4A's fight).
- A crash ends the flight only on Esc (exit 3); the bot now presses Esc 5 s after a crash or ejection.
Test: autotest `killme` (new) during the bot's MISN-1A landing -> wreck falls, crashes, exit 3
(`out/bot/botkill1a.txt`). Sweep 209 as 208.

## Bot Mavericks and missile defence (2026-12-18, acb69fc, 4ff931e)

- **Mavericks:** the unsteered Maverick flies along its launch velocity, which is the jet's flight path
  (not its nose), and falls about 1.7 deg/s. The bot steers its flight path onto a point above the
  target by the drop (1/2 g T^2, T at 310 m/s) and fires between 2.5 and 1.2 km with the path within
  2 deg. Hits: 1 in 3 (3C) and 1 in 5 over 3A/3C/8B; misses 90-320 m to the side (the path holds only
  1-3 deg; a tighter window never fires). The impact log now gives the distance from the target.
- **Missiles fired at the bot** (SAMs) inside 8 km: it beams them and drops chaff and flares inside
  5 km. MISN-3A / 8B no longer end with the bot shot down.
- **botSteer** pushes to bring the nose down (no more rolling inverted in a low dive).

Bot now (20 game min): 1A 588 won, 2A 637 won, 4A 786 won, 3A / 8B alive at the limit, 3B 212,
3C 53, 5A 0 this run (won in 5 of 7 earlier).

## Missions past 20 minutes (2026-12-19)

What keeps them going (the bot logs the enemies holding ENEMIES NEAR once a minute):
- **8A:** the last F-16 turns at about 130 m/s; the bot circles it at 230, 80-90 deg off, for minutes.
- **12B:** its TWPGOONs respawn; two always hold the autopilot.
- **3A / 7A:** Maverick passes that never fire (the flight path is seldom within the 2 deg the shot
  needs). After 3 passes without a shot the bot now goes to the next store (Mk 82s in 3A).
- **Bombs:** the break-off test now takes the heading error alone (from 4 km up the target sits 40 deg
  under the nose), and a bomb aims and drops from 9 km. The predicted miss still bottoms out about
  2 km off before the pass ends: the bomb aim needs work.

Tried and dropped (each changed fights that were won):
- Sending the AI at the nearest enemy (DESTROY TARGET): 1A 588 -> 489, 2A 637 -> 513, 8A / 12B ran on.
- The bot turning in on a target held 45-90 deg off for 30 s: 2A ran on, 4A lost (turned on a 74 m/s
  HAMMER), 8A ran on.

Bot now (v27): 1A 588, 2A 637, 4A 786 won; 3B 212; 3C 53; 5A 0; 3A runs on; 8B shot down by an F-16
missile this run (alive at the limit in v22).

## Bomb aim (2026-12-19)

- **Level bombing:** the heading takes out the cross-track miss, the height is held in a shallow
  descent, and the bomb goes when the predicted impact reaches the target along the track. (Steering
  the nose at `target + miss` dived the jet and moved the impact with it.) The prediction is exact:
  MISN-3A's Mk 82s landed on the predicted point, 9-45 m from the ZSU-23; 3A now ends inside 20 min,
  landed, 346 (was 98-187).
- Giving up the Mavericks restarts the 4-minute strike time for the next store.
- **Turn-round (fixed 2026-12-19):** `botSteer`'s big turn took its side from the error in the jet's
  own axes, which turn over with the bank (and the right axis, projected flat, swings toward the tail
  in a banked climb): the side flipped every 1.5 s, the jet rocked +-70 deg and climbed away, and
  the run ended out past 12 km. The side now comes from the heading alone (heading turned by 90 deg),
  held within 25 deg of dead astern: a target astern comes abeam in 5.5 s (was 13+ s, never).
- The bomb approach flies at 70% throttle (the turn-round at 380 m/s had a 5 km radius and came back
  in off its line), and the bot comes back in no sooner than 2 s after a release.
- Bombs now drop in 3A, 3C and 7A, 26-41 m from their targets.
- **SAM beaming checked (A/B, 12 missions, new turn vs old):** 98 beams / 31 hits against 96 / 28;
  4A, 12B, 5B, 9A, 11A and 13A identical. SAM hits: new 1 (8B's SA-2), old 0. The rest are
  air-to-air Sidewinders (8A new, 8B old), which depend on how each fight goes. The new turn does not
  make beaming worse.

Bot now (v38): 1A 588, 2A 637, 4A 786 won; 3A 247, 3B 212, 3C 111 (was 53); 7A runs on; 8B
crashed (SA-2).

## Next step (user to choose)

1. **Missions that run on** past 20 min: 5B, 6A, 9A, 13A (new in the A/B set) as well as 7A, 8A.
2. **Tighter flight-path control** for the Mavericks (the path wanders 1-3 deg).
3. **Slow targets in a turning fight** (8A): needs a change that doesn't upset 2A / 4A.

Out of scope, by the user's choice:
- Cutscenes and small front-end differences.
- The gaps on the skip list.

## How to run things

- **Build:**
  `CM=$(grep -m1 "^CMAKE_COMMAND:" out/build/windows/CMakeCache.txt | cut -d= -f2); "$CM" --build out/build/windows --config Release --target debugger`
- **Bot run:** run this headless and silent, from `out/build/windows/src/executables/debugger/Release`:
  `SDL_AUDIODRIVER=dummy ./debugger.exe --headless --autotest 'D:\development\librealspace\out\bot\bot.txt' MISN-3A.IFF`
  - `out/bot/bot.txt` holds `60 bot` / `72000 quit`.
  - The `objects` and `actors` commands write to `autotest.log` in the Release folder.
- **Original (DOSBox-X debugger):** use your own instance with its own ports and work folder, and
  set `DBX_WORK` for the helper scripts too:
  `DBX_PORT=5615 DBX_CMD_PORT=5616 DBX_WORK='D:\development\librealspace\out\dosbox_x5'`, then run
  `python -I scripts/dosbox_x/bridge.py` and `python scripts/dosbox_x/start.py MISN-3A`.
  - Take-off and autopilots: `keys.py --wait-flight 4:0B 18:50*2.0 23:26 40:1E 55:1E 70:1E`.
  - Maverick tools: `mav_place.py`, `mav_fire.py` and `find_near.py`. The save state is `mav3a_area2`.
- **Other sessions:** never stop DOSBox-X instances or bridges that another session started.
