# MISN-12B: the remake against GOG's original (2026-12-15, differs: Billy's engagement, GAPS item 42)

Same keys as `MISN-8B.md`. Original: `M3C_EARLY=1 m3c_watch.py 230 3 out/m12b/orig1.txt` from the start (game time
counted from the first autopilot press, about 40 s real); `fly_save.py 80 misn12b_80`, then `six_watch.py 60
out/m12b/six1.txt` from it. Remake: autotest `m12b.txt` (= `m8a.txt`), `m12b_a.out`, `m12b_autotest.log`.

## The mission

The player (F-16) and Billy take off with a Goon pair (TWPGOONA#16, TWPGOONR#17; SU-27s in the original) already
inbound over the base, so the autopilot never engages in either game: the hands-off player keeps the take-off pull
and climbs to 13-14 km.

## Agrees

- No jump; the Goons arrive slow (about 100-170 m/s) and pursue the climbing player without closing: in the
  original SU 9286 is 1.8-3 km from the player 57-72 s into the flight, in the remake TWPGOONA 0.4-2 km. Nobody is
  shot down in the first 200 s of either.

## Differs (open, GAPS item 42)

- **Billy's engagement.** The original's Billy breaks (14h) at about 98 s into the flight on SU 90C6, which has been
  pursuing Billy since about 75 s (its air target 9F60, 2.1-2.4 km from the player), by the engage reaction (1911:090e
  "air-engaged" repeatedly, no six mark and no 10h call: `six_watch.py`). It then stays at 7-8 km fighting the SUs and
  is 7-10 km from the player by 150-160 s. The remake's Billy follows the player up to 13.7 km; TWPGOONR#17 takes
  Billy as its target from 9 km and 30 deg below and never closes; Billy engages TWPGOONA only at about 253 s.
- In the run saved as `misn12b_80` Billy is already fighting at the save (5.5 km, the player at 12.7 km; `M3C_NOW=1
  m3c_watch.py 80 2 out/m12b/orig2.txt`): SU 9286 1.4-1.6 km from him, SU 90C6 closing from 2.9 km to 430 m and
  split-S at 24 s, both SUs pursuing. The original's runs from the start vary in when Billy engages (98 s in
  `orig1.txt`, before 80 s here), so the trigger needs an earlier state (fly_save at about 60 s).
- Next: from an earlier state, log who is on Billy's six (distance, bearing, heading difference against 1b55:0341's
  151 deg / 29 deg / 1400 m) when the original's Billy engages, and the same in the remake (`SC_CTLLOG`, the engage
  print), to see whether the SU closes on Billy in the original only, or the remake's test misses it.
