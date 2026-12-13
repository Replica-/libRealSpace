"""Dump the original's gun rounds every step, from a save state, with a logging breakpoint.

    python -I round_dump.py STATE [SECONDS] [OUT.txt]

The gun round of vtable 3032h (the MiG-29's in MISN-4B) moves in its update 58D5:1116 (vtable +14h): step =
velocity (+2Ch, 3 int32, 24.8 m/s) x the frame step DS:3235, plus random(2 x [+40h]) - [+40h] on each axis; then
the position (+12h) moves by it (329d:010d) and the distance flown (+38h) grows by the step's length. No gravity.
The breakpoint (58D5:11DC, after the move; live CS = load + 48D5h) dumps the round (DS:SI, 50h bytes) and the
frame step at each call; the game
keeps running. Prints, per round (by DS offset), its first and last dumps: position, velocity, |velocity|, +40h,
distance.
"""
import math
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402
import bplog  # noqa: E402
import states  # noqa: E402


def main():
    state = sys.argv[1]
    secs = float(sys.argv[2]) if len(sys.argv) > 2 else 30.0
    out = open(sys.argv[3], "w") if len(sys.argv) > 3 else None
    states.load(state)
    sc.stop_v86()
    load = sc.strike_load()
    sc.ex("BPDEL *")
    bplog.open_log()
    # 11DC: the return point after the move (a block start), SI = the round
    bid = bplog.add("%X:11DC" % (load + 0x48D5), "M=DS:SI,50", "M=DS:3235,4", resume=False)
    rd = bplog.Reader(from_start=True)
    sc.ex("RUN")
    time.sleep(secs)
    sc.stop_v86()
    bplog.delete(bid)
    sc.ex("RUN")
    # the round's DS offset is the first argument; its bytes are read through a second pass below, so log only the
    # pointer and step here, and dump a few rounds live afterwards is not possible: use M=DS:@SS:SP+4 instead
    lines = rd.lines()
    print("%d calls" % len(lines))
    if out:
        for r in lines:
            out.write("t=%.3f %s\n" % (r["t"], " ".join(m[2].hex() for m in r["mem"] if m)))


if __name__ == "__main__":
    main()
