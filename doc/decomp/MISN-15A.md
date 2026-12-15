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
