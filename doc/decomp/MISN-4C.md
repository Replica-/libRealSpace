# MISN-4C: the remake against GOG's original (2026-12-13)

Same method as `MISN-4A.md`. Original: `m3c_watch.py 600 2 out/m4c/orig1.txt` (the debugger link dropped at about
250 s), `M3C_EARLY=1 m3c_watch.py 120 2 out/m4c/orig2_early.txt` (samples through the autopilot jumps),
`m3c_watch.py 200 2 out/m4c/orig3.txt` (a second fight). Remake: autotest `m4c.txt` (= `m4b.txt`) and `m4c_short.txt`
(to frame 12000), with `SC_SEED=N` (new: seeds the debugger's random numbers; unseeded, every run is the same) for
seeds 1-4, `SC_PILOTLOG=NAME` (new: that AI pilot's sticks, bank, pitch and speed about once a second).

## The mission

The player (F-16) and Billy (actor 0, TEAM0: take off, then FOLLOW the player). Route: NAV 1 (area 1, 67000,
21000), AIR INTERDICTION (area 2, 22000, -26000: three C-130s escorted by two SU-27s), back to base. Area 1 holds an
SU-27 pair (HAMMERA #7 destroys the player, HAMMER #8 follows #7 then destroys) placed near the player when the area
activates, then a MiG-29 pair (#9, #10) when both are gone, and a Learjet in area 3 (same place).

## What agrees

- The autopilot: the first jump stops where the NAV 1 area begins, the area's SU-27s counting as live enemies
  (GOG's sub_AA4BD, the jump's count: a cast member on the enemy side that is not destroyed and has bit 2 of +39h
  clear, or that is active and destroyed): original (81491, 34958), remake (81217, 34798). The next three presses
  do nothing in both.
- The SU-27 pair appears 6-7 km behind the player and closes; the leader attacks with missiles from about 2-2.7 km
  at about 140-160 s; the player, hit, dives and is down at about 220-240 s in both (two original runs, four remake
  seeds).
- Billy engages the leader when it attacks (about 140 s in the remake, between 141 and 155-161 s in the original).
- Billy's maneuver choice: GOG's evaluates (read: pursuit 1797:014f is a flat 5; split-S 1797:02ca scores speed
  < 130 +2, |bearing| > 135 +2, distance < 2 x 4E39 (2800) +5, cap 8) and the selector's strict compare with a
  +-1 roll (1521:0e6c..0e93) are the remake's. So Billy's split-S scores 7 +- 1 against the pursuit's 5 +- 1 and wins
  three times in four; on a 6-6 tie the pursuit, earlier in the list, stays. Both original runs split-S'd; seeds 3
  and 4 do, seeds 1 and 2 tie and pursue.

## Fixed: the missile's blast, and the player's cockpit kill

Logged from a state saved about 120 s in (`misn4c_pre`): `m3c_watch.py` every 0.5 s (`out/m4c/orig4_fight.txt`,
`orig5_fight.txt`; read with Billy 9F3E against the leader CF8A) and `player_hits.py misn4c_pre 70 2`
(`out/m4c/hits1.txt`).
- Billy in the original: 07h pursuit in formation, then (leader attacking, 14.5 s) the 4 s break 14h, a short
  pursuit, the split-S at 21 s with the leader 1.3 km off, the zoom climb at 29 s, and at 31 s, 2.1 km from Billy
  and 125 deg off its track, the leader takes Billy as its target.
- The reason is the player: the first Sidewinder hit FUSELAGE for 18 (direct), and its explosion the next frame hit
  COCKPIT for 16 (RUDDER 10, RADIO 2, the pilot slot PLAYER 4 of 5); the second's explosion hit COCKPIT again, the
  pilot slot went, and the kill handler ran at 40 of 139 (28%). A dead aircraft is skipped by the target choice
  (1632:011e, flight block +96h bit 5), so the leader turned to Billy; the player's dive was the wreck's.
- The remake's missile blasts did no damage at all: the hit (`contactWith`, on the step from its start to its end)
  left the missile at the step's start, 35-55 m short of the player, and by the blast test the player was 50-67 m
  away, beyond the 30 m damage radius (damage x (R - d) / R, d past the F-16's radius). GOG's collision pass runs
  on the moved objects (sub_221F2 before sub_500A6), so the explosion starts where the missile's step ended, 1-20 m
  from the player. The remake's missile now ends its step there before the hit: its blasts hit COCKPIT for 13-16 (as
  the original's 16), and seed 3's player is killed by the pilot slot at the third missile (72 of 139), after which
  the leader turns on Billy (31 choices against Billy after 53 on the player).

## Was open: who the leader fights after Billy's split-S

- Original (both runs): at about 180 s both SU-27s target Billy; the player's dive is the missile hits'.
- Remake with the split-S (seeds 3, 4): only HAMMER #8 turns on Billy. Billy's split-S is followed by the zoom climb
  (score 9 after a split-S, as GOG's 1797:020e) and he ends 1.5-2.4 km behind and below the leader, more than 140 deg
  off its nose: the target choice (1632:011e as ported: unseen past 140 deg below level 2, +10 / +50 only within
  1400 m) keeps the player (69 against at most 29). The leader guns the player (4-7 hits by 200 s).
- Remake with the tie (seeds 1, 2): Billy pursues the leader from behind; his target is 150-170 deg off, so the
  turn direction flips each tick (the controller's bank target follows the sign of the angle) and he takes about
  35 s to come round, by which time the leader is 20 km away chasing the player; he then follows at its speed + 100
  (to 528 m/s). The leader guns the player down (14-16 hits).

(Both from before the blast fix above: the remake's player was never killed by the missiles, so the leader kept
it as a target and finished it with the gun.)
