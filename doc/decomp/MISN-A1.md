# MISN-A1 (Tactical Operations): the remake against GOG's original (2026-12-16, done: agrees)

First Tactical Operations mission compared (GAPS 62). The player flies an F-22B (TO-only object: own JDYN, HPTS and
SYSM, raw 8-bit textures; F22LOAD), Billy the F-16DES. Every file the base game and TO share (382 in BIGTRE.TRE and
TOBIGTRE.TRE) is byte-identical, so the remake loading BIGTRE first changes nothing.

## Running TO missions in the original

STRIKE.EXE always opens `sc.cfg`, whatever its command line names (DOSBox-X's file log, `SC_DOSLOG=1`): with the
base config it loads bigtre.tre / voclist.tre, finds no MISN-A1 and exits within a minute. `start.py` now copies
SCTO1.CFG (=liltre.tre, =tobigtre.tre, =tovoclst.tre) over the game copy's SC.CFG for a mission with a letter after
the dash, and STRIKE.EXE flies it like any base mission; the dosbox_x tools work unchanged. (TOPTTST1.EXE, TO's own
front end, takes no mission argument through the SCCD tail patch; not needed.)

Original: `M3C_EARLY=1 M3C_RESCAN=6 m3c_watch.py 330 4 out/ma1/orig1.txt` (to game 251 s). Remake: autotest `ma1.txt`
(= `m8x.txt`), `ma1_a.out`, `autotest_ma1.log`. One remake run crashed in the load (the log stops in the 'SHAPE'
lines); the rerun and an earlier short run loaded fine, not reproduced.

## The mission

"Locate Training Base", "Watch for Mirage training wings": Strike Base (-2472, 103454), NAV 1 (130000, 60000),
NAV 2 (150000, -75000), the Training Base, NAV 4, NAV 5 and three unnamed boxes; Mirage pairs (STRAINER /
SSTUDENT, MIRLOADM / MIRLOADA) in seven areas.

## Agrees, closely

- First press: both reach NAV 1, original Billy at (131528, 7014, -59415) 33 s in, remake player (130125, 7000,
  -59962).
- Second press: both stop in the NAV 2 scene with its Mirage pair, original player (147666, 7015, 58271), remake
  jump to (147523, 7074, 56063). The pair closes to 1.1 km (original game 58 s, remake 77 s), then falls back to
  12-17 km behind the climbing player (original 96C2 / 926C, pursuit 07h; remake 14-16 km).
- The hands-off F-22B at full throttle: original 477.6 m/s at 9940 m at game 246 s, remake 937 kt (482 m/s) at
  10090 m at 245 s, still climbing in both.
- Billy trails 12-14 km (original) / 15-17 km (remake), pursuing the Mirages.
