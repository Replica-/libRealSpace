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

- **Speed in the turn:** original 110-155 m/s (8F70 192 -> 132 m/s in 2 s, then 110-153), remake 115-184 (BRIT#9
  299 -> 252 -> 180, then 166-182 for 8 s before slowing to 115-134). At the same turn rate the remake's radius is
  about 650 m against about 500 m.
- **The first shot:** the original's leader goes into its attack (16h) at 2643 m as the turn ends and launches; its
  AIM-9M reaches the player about 28 s after the state in all three runs (one kill, one FUSELAGE + COCKPIT blast
  survived, the run from the start a kill). The remake's ends its turn at 2593 m but 27 deg off (GOG's quality gate
  is 25), and two seconds later 9 deg off at 2892 m, outside the 2 x 1400 = 2800 m that GOG's quality 167c:0cf6
  allows a level 2 pilot; the faster player then draws away to 4.6 km and the Tornado only closes back to 2734 m at
  about 120 s. Its missile kills the player at 132.9 s, about 60 s after the original's.

The quality rule is GOG's in both; the gap is the Tornado's energy in the hard turn (GAPS item 40).
