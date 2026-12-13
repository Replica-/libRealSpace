"""Who calls a routine of the running original, and how often: a logging breakpoint at its entry records the far return
address (SS:SP, far call) for SECONDS, and the callers are printed relative to STRIKE.EXE's load segment, so they read
as GOG listing addresses.

    python -I caller_log.py SEG:OFF SECONDS [near]   SEG:OFF as in the GOG listing (e.g. 52e0:0302); 'near' when the
                                                      routine is reached by a near call (then only IP is logged)
"""
import collections
import os
import struct
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import sc  # noqa: E402
import bplog  # noqa: E402


def main():
    seg, off = (int(v, 16) for v in sys.argv[1].split(":"))
    secs = float(sys.argv[2])
    near = len(sys.argv) > 3 and sys.argv[3] == "near"
    sc.stop_v86()
    load = sc.strike_load()
    # GOG listing segments are relative to a load segment of 1000h
    rseg = load + seg - 0x1000
    bplog.open_log()
    rd = bplog.Reader(from_start=True)
    bp_id = bplog.add("%X:%X" % (rseg, off), "M=SS:SP,4")
    calls = collections.Counter()
    t0 = time.time()
    while time.time() - t0 < secs:
        for r in rd.lines():
            m = r["mem"]
            if not m or m[0] is None:
                continue
            ip, cs = struct.unpack_from("<HH", m[0][2], 0)
            if near:
                calls["%04x:%04x" % (seg, ip)] += 1
            else:
                calls["%04x:%04x" % (cs - load + 0x1000, ip)] += 1
        time.sleep(0.3)
    sc.stop_v86()
    bplog.delete(bp_id)
    sc.ex("RUN")
    for k, n in calls.most_common():
        print("%s x%d" % (k, n))
    return 0


if __name__ == "__main__":
    sys.exit(main())
