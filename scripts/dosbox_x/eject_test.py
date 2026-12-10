"""Eject in the running original and follow the empty jet (GAPS item 10): remembers the player's aircraft object
(DS:[5092h]) before the ejection key (E, scancode 12h) and prints its position and the speed from position deltas
over game frames (frame step from sc.data_delta) every ~1 s, before and after.

    python -I eject_test.py [SECONDS_BEFORE SECONDS_AFTER]
"""
import math
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402


def sample(ds, obj, delta):
    sc.stop_v86()
    frame = sc.frame_counter(delta)
    step = struct.unpack("<i", sc.phys(0x70458 + delta, 4))[0] / 256.0
    x, y, z = (v / 256.0 for v in struct.unpack("<iii", sc.mem("%X:%X" % (ds, obj + 0x12), 12)))
    sc.ex("RUN")
    return frame, step, (x, y, z)


def main():
    before = float(sys.argv[1]) if len(sys.argv) > 1 else 4
    after = float(sys.argv[2]) if len(sys.argv) > 2 else 12
    sc.stop_v86()
    load = sc.strike_load()
    delta = sc.data_delta()
    ds = load + 0x6C4C
    obj = struct.unpack("<H", sc.mem("%X:5092" % ds, 2))[0]
    sc.ex("RUN")
    last = None
    t0 = time.time()
    ejected = False
    while time.time() - t0 < before + after:
        if not ejected and time.time() - t0 >= before:
            # the eject key needs a modifier as well (sub_13100: scancode 12h and byte_722D3 & 30h)
            mod = int(os.environ.get("EJECT_MOD", "1D"), 16)
            sc.ex("OUTP 64 D2")
            sc.ex("OUTP 60 %02X" % mod)
            time.sleep(0.1)
            sc.key(0x12, 0.15)
            time.sleep(0.1)
            sc.ex("OUTP 64 D2")
            sc.ex("OUTP 60 %02X" % (mod | 0x80))
            ejected = True
            print("-- eject", flush=True)
        f, step, p = sample(ds, obj, delta)
        if last is not None and f > last[0]:
            dt = (f - last[0]) * step
            v = math.dist(p, last[2]) / dt if dt > 0 else 0
            print("frame %d alt %.0f speed %.1f m/s (over %d frames)" % (f, p[2], v, f - last[0]), flush=True)
        last = (f, step, p)
        time.sleep(1.0)


if __name__ == "__main__":
    main()
