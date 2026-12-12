"""The formation step's globals in the running original (1911:17f2): DS:322F (multiplies the leader's velocity into the
per-frame step), DS:322B (multiplies the motion back into the wingman's velocity), the frame step dword_70458, and
the player's flight-block velocity (object +51h -> +8, int32 24.8 x3) against its displacement between two reads.

    python -I step_globals.py [SAMPLES]
"""
import math
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402
import objects  # noqa: E402


def snap(ds, player):
    sc.stop_v86()
    f = sc.frame_counter(objects._cache["delta"])
    dt = struct.unpack("<i", sc.phys(objects._cache["delta"] + 0x70458, 4))[0]
    g = sc.mem("%X:3228" % ds, 0x10)
    o = sc.mem("%X:%X" % (ds, player), 0x60)
    pos = struct.unpack_from("<iii", o, 0x12)
    blk = struct.unpack_from("<H", o, 0x51)[0]
    vel = struct.unpack_from("<iii", sc.mem("%X:%X" % (ds, blk), 0x20), 8)
    sc.ex("RUN")
    return f, dt, struct.unpack_from("<i", g, 3)[0], struct.unpack_from("<i", g, 7)[0], pos, vel


def main():
    n = int(sys.argv[1]) if len(sys.argv) > 1 else 5
    a, _ = objects.read_ds()
    player = struct.unpack_from("<H", a, objects.PLAYER_PTR)[0]
    ds = objects._cache["load"] + 0x6C4C
    prev = None
    for _ in range(n):
        s = snap(ds, player)
        f, dt, g322b, g322f, pos, vel = s
        line = "frame %d dt %d/256 322B %d (%.3f) 322F %d (%.4f) |vel| %.1f m/s" % (
            f, dt, g322b, g322b / 256, g322f, g322f / 256, math.sqrt(sum((v / 256) ** 2 for v in vel)))
        if prev is not None and f > prev[0]:
            disp = math.dist([p / 256 for p in pos], [p / 256 for p in prev[4]])
            line += "  moved %.1f m in %d frames = %.2f m/frame; |vel| x 322F = %.2f m/frame" % (
                disp, f - prev[0], disp / (f - prev[0]),
                math.sqrt(sum((v / 256) ** 2 for v in vel)) * g322f / 256)
        print(line, flush=True)
        prev = s
        time.sleep(2)


if __name__ == "__main__":
    main()
