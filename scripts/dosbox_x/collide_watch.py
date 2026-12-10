"""Watch GOG's AI collision test 1b55:0000(pilot far, object near) in the running original (GOG_AI_BEHAVIOURS.md 2.6).
Breaks at 0052 (the wrapping dx^2 + dy^2 prefilter passed) and 0248 (avoidance starts: 1632:000e, +1EA = 3), live
CS = load + 0B55h, and logs the frame, the pilot's world object, the other object and their distance.

    python -I collide_watch.py SECONDS [OUT]
"""
import math
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402

IPS = {0x0052: "prefilter-pass", 0x0248: "AVOID"}


def arm(cs):
    for ip in IPS:
        sc.ex("BP %04X:%04X" % (cs, ip))
    sc.ex("RUN")


def pos(ds, near):
    return [v / 256.0 for v in struct.unpack("<iii", sc.mem("%X:%X" % (ds, near + 0x12), 12))]


def main():
    secs = float(sys.argv[1])
    out = open(sys.argv[2], "w") if len(sys.argv) > 2 else None
    sc.stop_v86()
    load = sc.strike_load()
    delta = sc.data_delta()
    cs = load + 0x0B55
    ds = load + 0x6C4C
    sc.ex("BPDEL *")
    arm(cs)
    t0 = time.time()
    counts = {v: 0 for v in IPS.values()}
    while time.time() - t0 < secs:
        time.sleep(0.05)
        r = sc.regs("CS EIP")
        ip = r[1] & 0xFFFF
        if r[0] != cs or ip not in IPS or r != sc.regs("CS EIP"):
            continue
        ss, bp, si = sc.regs("SS EBP ESI")
        p_off, p_seg = struct.unpack("<HH", sc.mem("%X:%X" % (ss, (bp & 0xFFFF) + 6), 4))
        other = si & 0xFFFF
        wobj = struct.unpack("<H", sc.mem("%X:%X" % (p_seg, p_off + 0xD2), 2))[0]
        a, b = pos(ds, wobj), pos(ds, other)
        counts[IPS[ip]] += 1
        line = "frame %d %-14s own %04X other %04X d %.0f horiz %.0f" % (
            sc.frame_counter(delta), IPS[ip], wobj, other, math.dist(a, b), math.dist(a[:2], b[:2]))
        print(line, flush=True)
        if out:
            out.write(line + "\n")
            out.flush()
        sc.ex("BPDEL *")
        sc.ex("RUN")
        time.sleep(0.03)
        sc.stop_v86()
        arm(cs)
    sc.stop_v86()
    sc.ex("BPDEL *")
    sc.ex("RUN")
    print(counts, flush=True)


if __name__ == "__main__":
    main()
