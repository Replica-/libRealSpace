"""Follow an aircraft of the running original after it is killed (GAPS 13, MISN-2A's Learjet): flies MISN-2A to the
Learjet (m2_watch's keys up to the first autopilot), then samples one aircraft every PERIOD s: frame, frame step,
position (remake axes), the velocity from the last sample, and its control block (object +7 far pointer: pitch stick
+1Fh, roll +23h, 24.8, as stick_watch.py reads the player's) with the block's first 0x40 bytes in hex, so other
changing fields show.

    python -I wreck_track.py NAME_OR_EMPTY SECONDS PERIOD [OUT]      ("" picks the unnamed plane: the Learjet)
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
import objects  # noqa: E402


def s32(x):
    return x - 2 ** 32 if x >= 2 ** 31 else x


def main():
    want, secs, period = sys.argv[1], float(sys.argv[2]), float(sys.argv[3])
    out = open(sys.argv[4], "w") if len(sys.argv) > 4 else None

    def emit(s):
        print(s, flush=True)
        if out:
            out.write(s + "\n")
            out.flush()

    time.sleep(55)
    while m.frame() < 1:
        time.sleep(5)
    t0 = time.time()
    for at, code, hold, what in m2_watch.STEPS[:5]:
        while time.time() - t0 < at:
            time.sleep(0.2)
        sc.key(code, hold)
        emit("%6.1f s key %s" % (time.time() - t0, what))
    target = None
    while target is None and time.time() - t0 < 120:
        time.sleep(1)
        a, frame = objects.read_ds()
        rows, player = objects.objects(a, {0x25F6: "plane"})
        for p, *_ in rows:
            q = struct.unpack_from("<H", a, p + 0x1E)[0]
            name = a[q:q + 12].split(b"\0")[0].decode("latin-1") if q else ""
            if p != player and name == want:
                target = p
    emit("tracking DS:%04X" % target)
    load = objects._cache["load"]
    delta = objects._cache["delta"]
    ds = load + 0x6C4C
    last = None
    game = 0.0
    t1 = time.time()
    while time.time() - t1 < secs:
        sc.stop_v86()
        f = sc.frame_counter(delta)
        dt = struct.unpack("<i", sc.phys(delta + 0x70458, 4))[0] / 256.0
        o = sc.mem("%X:%X" % (ds, target), 0x60)
        vt = struct.unpack_from("<H", o, 0)[0]
        x, y, z = (v / 256.0 for v in struct.unpack_from("<iii", o, 0x12))
        coff, cseg = struct.unpack_from("<HH", o, 7)
        c = sc.mem("%X:%X" % (cseg, coff), 0x40)
        sc.ex("RUN")
        pitch = s32(struct.unpack_from("<I", c, 0x1F)[0]) / 256.0
        roll = s32(struct.unpack_from("<I", c, 0x23)[0]) / 256.0
        vel = ""
        if last is not None and f > last[0]:
            game += (f - last[0]) * dt
            span = (f - last[0]) * dt
            vx, vy, vz = ((x - last[1]) / span, (y - last[2]) / span, (z - last[3]) / span)
            vel = "v (%6.1f %6.1f up %6.1f) |v| %5.1f" % (vx, -vy, vz, math.sqrt(vx * vx + vy * vy + vz * vz))
        emit("frame %d game %.2f vt %04X pos (%.0f, %.0f, %.0f) %s stick pitch %.3f roll %.3f ctl %s" % (
            f, game, vt, x, z, -y, vel, pitch, roll, c.hex()))
        last = (f, x, y, z)
        if vt != 0x25F6:
            break
        time.sleep(period)


if __name__ == "__main__":
    main()
