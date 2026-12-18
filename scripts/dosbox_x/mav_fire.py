"""mav_fire.py TARGET_DS SECONDS [FIRE]: with the jet already placed, press T, optionally Space after 2 s, then every
0.5 s print the game frame, the target object's vtable and position, the player and every live missile
(vtable 2842h) with its distance to the target and the angle between its velocity and the target line."""
import math
import struct
import sys
import time

sys.path.insert(0, r"D:\development\librealspace\scripts\dosbox_x")
import sc  # noqa: E402

TGT = int(sys.argv[1], 16)
SECS = float(sys.argv[2])
FIRE = len(sys.argv) > 3

sc.stop_v86()
load = sc.strike_load()
ds = load + 0x6C4C
delta = sc.data_delta()
sc.ex("RUN")


def read():
    sc.stop_v86()
    d = sc.mem("%X:0" % ds, 0x10000)
    frame = sc.frame_counter(delta)
    sc.ex("RUN")
    return d, frame


def pos(d, o):
    x, y, z = struct.unpack_from("<iii", d, o + 0x12)
    return (x / 256, z / 256, -y / 256)


sc.key(0x14, 0.15)
print("T pressed", flush=True)
time.sleep(2.0)
if FIRE:
    sc.key(0x39, 0.15)
    print("Space pressed", flush=True)
    time.sleep(0.3)
    sc.key(0x50, 0.5)
t0 = time.time()
prev = {}
while time.time() - t0 < SECS:
    d, frame = read()
    for o in list(prev):
        vt0 = struct.unpack_from("<H", d, o)[0]
        if vt0 != 0x2842:
            print("    missile DS:%04X gone: vt %04X now at (%.0f %.0f %.0f), last (%.0f %.0f %.0f)" % (
                o, vt0, *pos(d, o), *prev[o]), flush=True)
            del prev[o]
    vt = struct.unpack_from("<H", d, TGT)[0]
    tp = pos(d, TGT)
    p = struct.unpack_from("<H", d, 0x5092)[0]
    pp = pos(d, p)
    line = "%5.1f s frame %d target vt %04X (%.0f %.0f %.0f) player (%.0f %.0f %.0f) d %.0f" % (
        time.time() - t0, frame, vt, *tp, *pp, math.dist(tp, pp))
    for o in range(0, 0x10000 - 0x20, 2):
        if struct.unpack_from("<H", d, o)[0] != 0x2842:
            continue
        mp = pos(d, o)
        if not (0 < mp[1] < 8000) or math.dist(mp, pp) > 20000:
            if o in prev:
                print("    missile DS:%04X out of the filter at (%.0f %.0f %.0f)" % (o, *mp))
                del prev[o]
            continue
        dist = math.dist(mp, tp)
        extra = ""
        if o in prev:
            v = [a - b for a, b in zip(mp, prev[o])]
            to = [a - b for a, b in zip(tp, mp)]
            nv, nt = math.hypot(*v), math.hypot(*to)
            if nv > 0 and nt > 0:
                c = sum(a * b for a, b in zip(v, to)) / nv / nt
                extra = " %.1f deg off" % math.degrees(math.acos(max(-1, min(1, c))))
        prev[o] = mp
        line += "\n    missile DS:%04X (%.0f %.0f %.0f) to target %.0f m%s" % (o, *mp, dist, extra)
    print(line, flush=True)
    time.sleep(0.2)
