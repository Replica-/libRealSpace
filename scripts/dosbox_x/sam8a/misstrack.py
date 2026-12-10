"""misstrack.py SECONDS [OUT|- [X UP Z PERIOD]]: follow the original's missiles (DS objects with vtable 2842h, position 24.8 at +12h)
and the player (DS:[5092h]); print game frame, frame step, player position and each missile's position and
distance to the player (remake axes x, up, z). Stops the game for a moment at each sample.
"""
import math
import struct
import sys
import time

sys.path.insert(0, r"D:\development\librealspace\scripts\dosbox_x")
import sc

VT = 0x2842
secs = float(sys.argv[1])
out = open(sys.argv[2], "w") if len(sys.argv) > 2 and sys.argv[2] != "-" else None
# optional hold: misstrack.py SECONDS OUT|- X UP Z PERIOD puts the player back there (remake axes) every PERIOD s
hold = None
if len(sys.argv) > 6:
    hx, hup, hz, period = (float(v) for v in sys.argv[3:7])
    hold = struct.pack("<iii", int(hx * 256), int(-hz * 256), int(hup * 256))
next_hold = 0.0
sc.stop_v86()
load = sc.strike_load()
delta = sc.data_delta()
ds = load + 0x6C4C
sc.ex("RUN")
t0 = time.time()
best = {}
while time.time() - t0 < secs:
    sc.stop_v86()
    d = sc.mem("%X:0" % ds, 0x10000)
    frame = sc.frame_counter(delta)
    dt = struct.unpack("<i", sc.phys(delta + 0x70458, 4))[0] / 256.0
    if hold is not None and time.time() >= next_hold:
        next_hold = time.time() + period
        pp0 = struct.unpack_from("<H", d, 0x5092)[0]
        sc.ex("SM %X:%X %s" % (ds, pp0 + 0x12, " ".join("%02X" % c for c in hold)))
    sc.ex("RUN")
    pp = struct.unpack_from("<H", d, 0x5092)[0]
    px, py, pz = (v / 256.0 for v in struct.unpack_from("<iii", d, pp + 0x12))
    player = (px, pz, -py)
    rows = []
    for off in range(0, 0x10000 - 0x20, 2):
        if struct.unpack_from("<H", d, off)[0] != VT:
            continue
        x, y, z = (v / 256.0 for v in struct.unpack_from("<iii", d, off + 0x12))
        m = (x, z, -y)
        dist = math.dist(m, player)
        if dist > 40000:
            continue
        best[off] = min(best.get(off, 1e9), dist)
        rows.append("%04X (%.0f %.0f %.0f) d %.0f" % (off, m[0], m[1], m[2], dist))
    line = "frame %5d dt %.4f player (%.0f %.0f %.0f)  %s" % (frame, dt, player[0], player[1], player[2],
                                                            "  ".join(rows))
    print(line, flush=True)
    if out:
        out.write(line + "\n")
    time.sleep(0.3)
print("closest:", "  ".join("%04X %.0f" % (k, v) for k, v in best.items()), flush=True)
if out:
    out.write("closest: " + "  ".join("%04X %.0f" % (k, v) for k, v in best.items()) + "\n")
