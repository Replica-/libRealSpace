"""Find the player's velocity vector in the original's data segment.

Takes two position samples of the player (DS:[5092h] object, position 24.8 at +12h), estimates the direction of
motion, then scans DS for three int32 24.8 values pointing the same way with a plausible size. Prints candidates.

    python -I find_velocity.py
"""
import math
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402


def pos(ds):
    ptr = struct.unpack("<H", sc.mem("%X:5092" % ds, 2))[0]
    obj = sc.mem("%X:%X" % (ds, ptr), 0x20)
    return [v / 256.0 for v in struct.unpack_from("<iii", obj, 0x12)], ptr


def main():
    sc.stop_v86()
    load = sc.strike_load()
    delta = sc.data_delta()
    ds = load + 0x6C4C
    p0, ptr = pos(ds)
    f0 = sc.frame_counter(delta)
    sc.ex("RUN")
    time.sleep(1.0)
    sc.stop_v86()
    p1, _ = pos(ds)
    f1 = sc.frame_counter(delta)
    seg = sc.mem("%X:0" % ds, 0x10000)
    sc.ex("RUN")
    d = [b - a for a, b in zip(p0, p1)]
    n = math.sqrt(sum(c * c for c in d))
    print("player DS:%X moved %.1f m in %d frames, dir %s" % (ptr, n, f1 - f0, [round(c / n, 3) for c in d]))
    u = [c / n for c in d]
    for off in range(0, 0x10000 - 12, 2):
        v = [x / 256.0 for x in struct.unpack_from("<iii", seg, off)]
        m = math.sqrt(sum(c * c for c in v))
        if 30.0 < m < 1500.0:
            cos = sum(a * b for a, b in zip(u, v)) / m
            if cos > 0.995:
                print("DS:%04X |v| %.1f  %s  cos %.4f  (player obj +%X)" % (off, m, [round(c, 1) for c in v], cos,
                                                                         off - ptr))


if __name__ == "__main__":
    main()
