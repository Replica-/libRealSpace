# DOSBox-X crashes under heavy debugger reads (2026-12-12)

While comparing MISN-2A's Learjet (`scripts/dosbox_x/wreck_track.py`), DOSBox-X crashed twice when the scripts read
it through the debugger many times a second during the original's autopilot fly-by. This file records what was
done, what was seen and how to avoid it. The exact cause inside DOSBox-X was not isolated.

## Set-up

- DOSBox-X started by `scripts/dosbox_x/start.py MISN-2A`, with its own work folder and ports
  (`DBX_WORK=out\dosbox_x3`, `DBX_PORT=5595`, `DBX_CMD_PORT=5596`).
- `scripts/dosbox_x/bridge.py` in the background, holding the connection to DOSBox-X's debugger.
- The game flown with m2_watch's keys up to the first autopilot (key A about 40 s into the flight).

## The read pattern that crashed it

Each sample of `wreck_track.py`'s search loop (`objects.read_ds()`) does:

1. `sc.stop_v86()`: up to 100 rounds of `BREAK`, `EV EFLAGS CR0`, `RUN` and a 20 ms sleep, until the CPU stops in
   V86 or real mode.
2. Four `MEMDUMPBIN` commands of 4000h bytes (the game's 64 KB data segment). Each writes `MEMDUMP.BIN` into the
   work folder; the script deletes the file first and polls until it has the full length.
3. A read of the frame counter, then `RUN`.

The loop ran this every 0.1 s, then every 0.15 s, with a lighter read (60h bytes of the object, 40h of its
control block, 20h of the player) once the Learjet was found. Both crashes happened while the original was in its
autopilot fly-by.

## What was seen

- The frame counter stopped (1573 or 1574) and the positions stopped changing. It looked like the game was
  frozen, but the scripts were reading from a broken link.
- `bridge.py` ended with `ConnectionResetError: [WinError 10054] An existing connection was forcibly closed by the
  remote host`.
- Commands then returned `ERR timeout` and `ERR dosbox not connected`; `sc.regs` failed with
  `ValueError: invalid literal for int() with base 16: 'ERR'`.
- The second time the DOSBox-X process had exited by itself: `Stop-Process` found no process with its id.
- In a separate instance where the link survived, the CPU was found in the BIOS (CS F000) and a screenshot
  (`shot.py`) was black. That instance did not leave the fly-by in 30 s or after an A key.

## Reproducing it (not done on purpose)

1. Start the bridge and `start.py MISN-2A` as above.
2. Run `wreck_track.py "" 10 0.15 OUT` with its fly-by wait removed (the `time.sleep(7)` after the keys). It
   presses the keys, then calls `objects.read_ds()` every 0.1 s from the moment the autopilot starts.
3. Watch `bridge.log` for the reset and check whether the DOSBox-X process is still alive.

Not tested: whether the reads alone crash it (in normal flight they did not: the same loop at 0.3 s ran a whole
wreck fall), whether the `BREAK` / `RUN` rounds of `stop_v86` matter more than the dumps, and whether only the
fly-by state is affected.

## How to avoid it

- Leave the debugger alone during the autopilot fly-by. `wreck_track.py` now sleeps 7 s after the autopilot key
  before its first read, and the third run went through.
- Keep the sampling period at 0.2-0.3 s, and once the object's address is known read only its bytes, not the
  whole data segment.
- When the bridge log shows a reset, restart both: stop the DOSBox-X pid (if it is still running), stop the bridge
  task, start the bridge again, then `start.py`. Results read after a reset are stale and must be thrown away.
- Stop only your own DOSBox-X pid; other sessions may run their own instances.
