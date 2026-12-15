# MISN-15A: the remake against GOG's original (2026-12-15, differs: the trailing SU-27's distance and launches, GAPS item 45)

Same keys as `MISN-8B.md` (the earlier held-player tests are in GAPS item 9). Original: `M3C_EARLY=1 m3c_watch.py
420 4 out/m15a/orig1.txt` from the start (game time counted from the first autopilot press); `fight_log.py 40 300
out/m15a/fight1.txt` (another run). Remake: autotest `m15a.txt` (= `m8a.txt`), `m15a_a.out`, `m15a_autotest.log`;
remake times below are mission seconds and (+N) the seconds after its first autopilot press (frame 2400).

## Agrees

- The autopilot jumps bring the SU-27 pair (SU2798F4 / SU279AB4; JACKALA#5 / JACKALA#4) close to the player at
  about 11-12 km; one of them falls back and opens to about 19 km (original SU 98F4 at 176 s, remake JACKALA#5 18
  km) and later comes back at 560-600 m/s; the other sits behind the climbing player and attacks.
- The attacker's speed: it closes from about 2.5-2.9 km and then holds the player's speed (the attack's wanted
  speed) behind it, as the player climbs to 14-16 km.
- The first Sidewinder comes at the same moment: original first attack 223 s, launch in `fight1.txt`; remake
  launch at +227 s from 2.8 km.

## Differs (open, GAPS item 45)

- **Where the attacker settles.** Original SU 9AB4 closes about 30 m/s faster than the player (vel 512-542 against
  497-507) and settles 1.04-1.12 km behind (279-335 s), in 16h attack most of the time; the remake's JACKALA#4 closes
  about 17 m/s faster (indicated 1026-1040 kt against 999-1006 kt) and settles 1.63 km behind (+301-313 s), then
  falls back to 3.5 km by +373 s.
- **Launches.** Original: one launch and one try 28 s later that does not launch (the station lock or the seeker
  choice 4922:10fe refused, at about 1 km), none after in 300 s, no hit. Remake: a Sidewinder every 30 s (the TH
  launch gap) at 2.8 / 2.2 / 1.7 / 1.7 / 2.3 km (+227, +257, +287, +315, +343 s); the first hits the fuselage (70)
  and its blast the cockpit (28), the player survives.
- Lead: the remake fired a SWINDERM first and then SWINDERJs; GOG may keep the station on the emptied type (GAPS 45).
- Next: whether the original refuses the second launch for the short range (a minimum range in the seeker choice
  or the attack's quality 0cf6 at 1 km) or the lock, and why the remake's attacker closes at half the rate at
  15 km (thrust / drag at altitude, or the pursuit's target + 100 speed rule).

## GAPS 45: the SU-27's loadout (2026-12-15)

- The original fired **two** Sidewinders, not one: `fight1.txt`'s second "try" returned the player (A824), which is
  a launch (the launch breakpoint at 167c:0c0d is reached only by a jump, see `MISN-6A.md`).
- Read live with `scripts/dosbox_x/stores_dump.py 98F4 9AB4` in state `misn15a_pre` (fly_save.py 225 s): stations
  30MM (0800), SWINDERM (type bit 0001, seeker 2), SWINDERJ (0002, seeker 1); stores 30MM 900, then one SWINDERM,
  SWINDERJ, SWINDERJ, SWINDERM. SU 9AB4 had already used one 9J at that point.
- The remake loaded SWINDERJ x2 on each middle hardpoint (six Sidewinders in all) and fired five. GOG's loader
  (4be1:0f93 -> 4be1:1445 / 0bed) is ported in `SCPlane::InitLoadout`: one AIM-9 per hardpoint of type 1, 2 or 4.
- GOG's station choice 4922:28c4 with mask 3 takes a loaded 9M first (287e), then the 9J; its launch 4f54:037d for
  the 9J's seeker 1 refuses only when the two velocities point more than 90 deg apart (611e:01d4 is a dot
  product, not a distance): no minimum range.
- With the lighter SU-27 the remake's attacker no longer comes back after the head-on pass in any of 5 autotest
  variants (old loadout: 3 of 5 attacked): GAPS 46.

## GAPS 46: the attacker's turn-back after the head-on pass (2026-12-15, no change)

- Original state `misn15a_jump` (`fly_save.py 92`, 7 s after the last autopilot press). Logs in `out/m15a`:
  `ctl_jump.txt` (`ctl_state.py`, 60 s), `geo_jump.txt` (`pursuit_geo.py`), `force_jump.txt` (`force_all.py`),
  `lift_jump.txt` (`lift_terms.py`: 5401:02e8, alpha_eff, q, +66h, +7Eh, lift), `fps_jump.txt` (29.9 frames/s,
  322F = 10/256). Remake: `m15a_c.out` (`SC_CTLLOG=JACKALA#4 SC_FORCELOG=JACKALA#4`), `m15a_fr*.out`
  (`SC_GOG_FRAME`).
- Agrees: geometry at the state (3708 m / 14 / -76 against 3467 / 14 / -73), controller states and targets, roll
  steps (7.8 deg/s a step, 235 max), side force under full rudder (-238 / -241 kN), lift gain 7.0, mass, pitch rate.
- The fork: the pitch error reaches -16 (roll-in toward bank 180) while the turn angle is under 31. The original's
  turn angle passed 31 at bank -30, so it held -70 / -140 and came round within 15 s (turn angle never past 50). The
  remake's nose rose faster (alpha 4.77 against 4.20, lift 490 against 428 kN), it rolled in at turn -17, reached
  226 deg/s before the bank target flipped and overshot into a 20 s roll limit cycle, then never caught the climbing
  player.
- The alpha bias follows the frame length of GOG's integer attitude rotation: at the original's 0.0391 s the remake
  holds 4.34 against command 4.42 (original 4.26 / 4.41); at the default 0.0444 s, 4.85 / 4.58.
- Attacks in 4 of 8 rotation frame lengths (0.0366, 0.0391, 0.0440, 0.0444 attack; 0.04436, 0.0442, 0.0446, 0.0448
  do not). The original attacked in its three runs, all at DOSBox-X's 30 frames a second.
