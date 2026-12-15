# MISN-10C: the remake against GOG's original (2026-12-16, done: agrees)

GAPS 52 / 56. Same method as `MISN-10A.md`. Original (own DOSBox-X, `out\dosbox_x4`): `M3C_EARLY=1 M3C_RESCAN=6
m3c_watch.py 300 4 out/m10c/orig1.txt` (the player dies at game 101 s, the game then stops at the end screen and the
watch ends on a debugger timeout). Remake: autotest `m10c.txt` (= `m8x.txt`), `m10c_a.out`, `autotest_m10c.log`.

## The mission

"Destroy complex": Strike Base, Target (44000, -127000) and an unnamed area (15000, -40000). An F-15 pair
(F15LOADA) and two A-10s (A10LOAD) wait in area 2. The player (F-16DES) and Billy (BMBLOADH).

## Agrees

- First press: both stop in a scene on the way with the F-15 pair, original (-13714, 1979, 37280), remake jump to
  (-14260, 2007, 35218).
- The pair is placed 3.1 km (original) / 3.9-4.1 km (remake) from the player and pursues and attacks it at once
  (07h / 16h, remake 7 / 22); Billy engages them (original Immelmann 05h on 912E, remake breaks).
- The hands-off player dies in both, about the same time after the landing: the original's is gone at game 101.5 s,
  the remake's takes an F-15 Sidewinder at 116.4 s (FUSELAGE 46, blast COCKPIT 39). The watch does not log what hit
  the original's player.

## Not compared

- After the player's death: in the remake Billy then guns both F-15s and the A-10s appear (placed at 149 s); the
  original's run ended at the end screen.
