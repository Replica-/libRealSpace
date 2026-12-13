# MISN-5B: the remake against GOG's original (2026-12-14, in progress)

Same method as `MISN-4C.md`. Original: `m3c_watch.py 420 2 out/m5b/orig1.txt`, `m3c_watch.py 280 2
out/m5b/orig2.txt`, save state `misn5b_accel` (about 120 s in, the first MiG-21s accelerating back after their first
pass), `M3C_NOW=1 m3c_watch.py 70 0.5 out/m5b/accel1.txt` from it, `mass_watch.py`. Remake: autotest `m5b.txt`
(= `m4c.txt`), `m5b_short.txt` (to frame 24000), seeds 1-3 (identical up to the first kill: no random draw decides
anything before it).

## The mission

Giza (area 1, 96000, -103000): three MiG-21s at a time (#4-6, then #7-9 after 3 kills, program 5), two Mirages
(#10, #11) defending two TU-20s (#14, #15) that bomb the pyramids; Billy (#13) follows the player. Hands-off, the
player never gets past the first wave in either game.

## What agrees

- The autopilot: one jump, stopping where the Giza area begins; the next presses do nothing.
- At 95 s (real time) the player is at (91.5k, -99.2k) in the remake and the three MiG-21s are 1.0-1.8 km away in
  both; they pass, slow to 110-180 m/s around 105-116 s and come back.
- The MiG-21's flight: mass 7780-7802 kg in the original (`mass_watch.py`, the force sum's divisor) against the
  remake's 7918; thrust term about 79 kN at 4 km (the remake's 88.2 kN less the altitude lapse); acceleration at
  full throttle, in game seconds, 7-8 m/s^2 at 150-250 m/s and 5-6 at 260-300 m/s in the original (`accel1.txt`),
  about 6.7 at 200-250 m/s in the remake. (A first reading of 3.6 against 6.4 mixed real and game time and took the
  MiGs while they turned.)
- The remake's MiGs attack with the gun from about 1.35 km (51 attacks, 381 gun frames) and every round falls short
  (the TRCR flight, `MISN-4B.md`); no hit on the player in 500 s in either game.

## Differs: when the MiGs come back, and Billy's engagement

- Original: around 160 s the nearest MiG is 3.7 km off (the others 5.8 and 8.7); a MiG attacks from about 1 km at
  220-250 s and Billy engages then (s3/3), shooting it down about 15 s later (run 2: engaged 224 s, down by 235 s;
  run 1: engaged by 248 s, the one kill at about 350 s).
- Remake: MIG-21A is 1.7 km off at 165 s, gets on the player's tail and Billy engages at 150 s real (164.7 game,
  radio "You've got one on your tail"); his kills come at about 254 and 309 s.

Next: from `misn5b_accel`, log the three MiGs' maneuvers and positions every 0.5 s for 60 s in the original and
compare with the remake's from frame 7200, to see where the remake's MIG-21A turns back sooner.
