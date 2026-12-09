SA-2 runs in the original's MISN-8A (GOG_BUILD.md, "SA-2 sites and the original's integer missile steering").

Start the original with `start.py MISN-8A` (and `bridge.py`), then:

    python -I run8a.py 0          take off as the remake's samrun8a.txt, put the player 12 km west of STASAMLN#45
    python -I misstrack.py 100    every missile (vtable 2842h) against the player, closest passes
    python -I aimtrace.py 40      the steering's aim, lead and target velocity (breakpoint 4EBE:03E7)
    python -I rottrace.py 30 91FE roll, pitch and the 8.8 matrix before / after one steering call

`place.py`, `findpos.py`, `misstgt.py`, `dyndump.py` and `steertrace.py` are the smaller probes used on the way.
For a second DOSBox-X next to another session's, set `DBX_WORK`, `DBX_PORT` (start.py, bridge.py) and
`DBX_CMD_PORT` (bridge.py and these scripts), e.g. out\dosbox_x3, 5595, 5596.
