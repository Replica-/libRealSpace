# MISN-9B: the remake against GOG's original (2026-12-15, differs: the Tornados' first shot is a minute late)

Same keys as `MISN-8B.md`. Original: `fight_log.py 30 220 out/m9b/fight1.txt` from the start; `fly_save.py 47
misn9b_jump1` (about 3 s after the jump), then from that state `M3C_NOW=1 m3c_watch.py 70 2 out/m9b/orig2.txt` and
twice `player_hits.py misn9b_jump1 110 3 out/m9b/hits1.txt / hits2.txt`. Remake: autotest `m9b.txt` (= `m8a.txt`),
`m9b_a.out`, `m9b_autotest.log`.

## The mission

Germany. The player (F-16) and Billy escort an A-10 pair to a castle; six Tornados (BRIT pilots), sixteen 40 mm
guns and four radars. The first autopilot press stops short of Nav 1 in its scene, which places a Tornado pair
2.5-2.8 km ahead of the player, flying its way (placement 1: offset (200, 450, -2800) and (100, 400, -2500), azimuth
350, speed 265).

## Agrees

- The jump and the placement (remake player (-15932, 3529, 41191), the original's about 360 m from it once flown
  back to the jump).
- Both Tornados turn back the long way, left through about 300 deg, at the same rate (original 15.7 deg/s from 4 to
  73 deg over 18.5 game s, remake 15 deg/s from 42 to 73 deg over 22 s), and come within 1.2-1.3 km of the player
  halfway round, then fall in behind it.

## Differs

- **Speed in the turn (corrected 2026-12-15, GAPS item 40):** the remake figures first written here (299 -> 180 m/s)
  were misread. Logged per tick, the leader (remake BRIT#9, original TORNCF22 = flight block 8FE8) goes 265 -> 145
  m/s in the remake and 267 -> 122 in the original, both back up to about 165 halfway round and down to 106-113 at
  the end of the turn. The flight model agrees (same alpha and drag at equal q, same bleed under full pull, same
  roll limits); the remake's phases (roll-in swing, pulls, inverted rolls) run about a second shorter, so its
  leader passes the player at 1257 m against 984 m.
- **The first shot:** the original's leader goes into its attack (16h) at 2643 m as the turn ends and launches; its
  AIM-9M reaches the player about 28 s after the state in all three runs (one kill, one FUSELAGE + COCKPIT blast
  survived, the run from the start a kill). The remake's ends its turn at 2593 m but 27 deg off (GOG's quality gate
  is 25), and two seconds later 9 deg off at 2892 m, outside the 2 x 1400 = 2800 m that GOG's quality 167c:0cf6
  allows a level 2 pilot; the faster player then draws away to 4.6 km and the Tornado only closes back to 2734 m at
  about 120 s. Its missile kills the player at 132.9 s, about 60 s after the original's.

The quality rule is GOG's in both. GAPS item 40 checked the Tornado's energy in the turn and found it the
original's: the remake's leader misses the 25 deg gate by 2 deg because GOG's stick controller decides its bands a
frame apart in the two games, not because of the flight model.

Tools (item 40): `SC_FORCELOG=NAME#ID` (thrust, lift, drag, alpha, stick, alpha command, roll rate and its limit per
tick), `SC_CTLLOG=NAME` (GOG's controller per tick), `force_all.py misn9b_jump1 25 out/m9b/force1.txt`,
`ctl_state.py misn9b_jump1 16 out/m9b/ctl1.txt` (new: ctl_log.py from a state), `ctl_log.py 38 14
out/m9b/ctl_start.txt` (from the start, across the jump).
