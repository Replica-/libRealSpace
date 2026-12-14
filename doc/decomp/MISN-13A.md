# MISN-13A: the remake against GOG's original (2026-12-15, differs: the MiG pair's spacing, GAPS item 43)

Same keys as `MISN-8B.md`. Original: `M3C_EARLY=1 m3c_watch.py 230 3 out/m13a/orig1.txt` from the start (game time
counted from the first autopilot press); `fight_log.py 40 90 out/m13a/fight1.txt`; states `misn13a_jump0`
(`fly_save.py 41.5`, about 1 s after the jump) and `misn13a_jump` (45 s); `ctl_state.py` from each
(`out/m13a/ctl0.txt`, `ctl1.txt`); pilot levels read from pilot +B0h. Remake: autotest `m13a.txt` (= `m8a.txt`),
`m13a_a.out`, `m13a_autotest.log`; `m13a_late.txt` (keys 43 s late, see `MISN-12B.md`), `m13a_late.out`;
`SC_CTLLOG=AMMIG29` / `AMMIG29A` with `m13a_short.txt` (`m13a_ctl_AMMIG29*.out`).

## Agrees

- The player starts in the air (about 4.1 km) with Billy ahead; the first autopilot press jumps to the nav point
  and the MiG-29 pair (MIG28EEE / MIG2CF78; AMMIG29A#6 / AMMIG29#5) appears 3 km behind and about 0.4-0.9 km above.
- Both MiGs pursue the player and close to about 1 km (original 2.9 -> 1.0 km in 27 s, remake 3.2 -> 1.0 km in about
  36 s), attacking (16h / 22) from 1.2-1.4 km. Billy engages them by the engage reaction in both.
- Pilot levels: MIG28EEE level 2, MIG2CF78 level 1 (pilot +B0h); the remake's AMMIG29A level 2 (roll stick 16),
  AMMIG29 level 1 (10).

## Differs (open, GAPS item 43)

- **Spacing.** The original's MIG2CF78 stays 74-78 m ahead of MIG28EEE along the line to the player at equal speed
  (vel within 0.4) from 37 to 55 s, 20-35 m below it; only the attacks reshuffle them (60-110 m). In the remake the
  level-2 AMMIG29A is 3-6 m/s faster than its leader while both accelerate at full throttle (it dived lower), closes
  from 112 to 20 m within 15 s and to 4 m at about 100 s: COLLISION at 95 s, both destroyed (`m13a_a.out`). In the
  late run they close to 24 m and separate when attacked.
- **The dive after the jump** (pitch target -19 in the original from the first tick): the original's MiGs roll toward
  inverted with the bank rising 2, 4, 7, 11, 16, 22 ... per tick and hold pitch at 0 to -3 until inverted. MIG2CF78
  then noses down to -19 within about 1.5 s and rolls back level with one 15-deg overshoot; MIG28EEE (level 2)
  overshoots to -123 and wobbles around 180 for about 2 s before its nose drops, then overshoots -53 / +34 when
  rolling level and settles. The remake's first tick has pitch target -59, bank target -140, turn -76; AMMIG29A rolls
  the other way at once (roll rate 253 at 0.25 s), its pitch falls to -16 within 1 s while still 36-60 deg short of
  inverted with pitch stick 0, and it then hunts around wings level (+76 / -65 / +47 / -61 / +36 ...) for 4 s.
- The original's MIG28EEE goes "none" from 70 s, sinks 2 km and is gone at 89 s while MIG2CF78 fights on: not a
  mid-air collision (GOG's kills both), probably Billy's fire (his target was MIG2CF78 just ahead of it). Not
  checked: `fight1.txt`, another run, logged no hit or kill from 40 to 130 s.
