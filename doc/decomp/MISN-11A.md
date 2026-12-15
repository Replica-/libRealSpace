# MISN-11A: the remake against GOG's original (2026-12-16, done: agrees)

GAPS 52 / 58. Same method as `MISN-10A.md`. Original (own DOSBox-X, `out\dosbox_x4`): `M3C_EARLY=1 M3C_RESCAN=6
m3c_watch.py 330 4 out/m11a/orig1.txt` (the player dies at about game 88 s, the game stops at the end screen and the
watch ends on a debugger timeout). Remake: autotest `m11a.txt` (= `m8x.txt`), `m11a_a.out`, `autotest_m11a.log`.

## The mission

"Defend sentry": Strike Base (74000, 4000), the Sentry box (80000, -100000) and three boxes on the line back to the
base. Sixteen F-18s (PUNK / PUNKA / PUNKR, F18LOADA) in pairs around the Sentry (SENTRYF, AWACS, team 1) and along
the line. The player (F-16DES) and an F-15 wingman (SURFDUDE, F15LOADA).

## Agrees

- First press: both stop in the Sentry's scene, original (78883, 2920, 80021), remake jump to (78899, 2962, 80291).
  The first F-18 pair (offsets (5000, 7000) / (5000, 7100)) is placed in both, 5.3-6.5 km out in the original and
  2.7-3.7 km by the remake's first sample, and attacks the player (16h / 22).
- SURFDUDE engages the pair (original pursuit 07h of 92C4, later navigate 15h; remake drifts to 10 km).

## Differences seen, not chased

- Outcome: the original's hands-off player loses height from game 61 s and is gone at about game 88 s (cause not
  logged by the watch); the remake's PUNKA closes to 300 m and guns the player down at 205 s (five 14-point hits).
  One run each.
