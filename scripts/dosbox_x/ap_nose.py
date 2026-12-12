"""The player's orientation rows (object +2Ch, 3 x int32 24.8: span, nose, up; what vtable +3Ch gives the formation
guidance) through the climb, the autopilot key and the jump, every 2 s: does the jump leave the nose short (|nose| =
cos of the pitch at the key)? Start the game with start.py first; flies m2_watch.STEPS[:4] (the 4th is the
autopilot key).

    python -I ap_nose.py [SECONDS_AFTER]
"""
import math
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402
import misn1a_combat as m  # noqa: E402
import m2_watch  # noqa: E402


def read(t0, what=""):
    sc.stop_v86()
    load = sc.strike_load()
    ds = load + 0x6C4C
    player = struct.unpack("<H", sc.mem("%X:5092" % ds, 2))[0]
    o = sc.mem("%X:%X" % (ds, player), 0x60)
    sc.ex("RUN")
    r = [v / 256 for v in struct.unpack_from("<9i", o, 0x2C)]
    span, nose, up = r[0:3], r[3:6], r[6:9]
    ln = math.sqrt(sum(c * c for c in nose))
    pitch = math.degrees(math.asin(max(-1, min(1, nose[2] / ln)))) if ln else 0
    print("%6.1f s |span| %.4f nose (%.4f %.4f %.4f) |nose| %.4f pitch %.1f up (%.4f %.4f %.4f) %s" % (
        time.time() - t0, math.sqrt(sum(c * c for c in span)), *nose, ln, pitch, *up, what), flush=True)


def main():
    after = float(sys.argv[1]) if len(sys.argv) > 1 else 20
    time.sleep(55)
    while m.frame() < 1:
        time.sleep(5)
    t0 = time.time()
    steps = m2_watch.STEPS[:4]
    for at, code, hold, what in steps:
        while time.time() - t0 < at:
            if time.time() - t0 > 12:
                read(t0)
            time.sleep(2)
        if at == steps[-1][0]:
            read(t0, "just before " + what)
        sc.key(code, hold)
        print("%6.1f s key %s" % (time.time() - t0, what), flush=True)
    t1 = time.time()
    time.sleep(7)  # off the debugger during the jump (DOSBOX_X_DEBUGGER_CRASH.md)
    while time.time() - t1 < after:
        read(t0)
        time.sleep(2)


if __name__ == "__main__":
    main()
