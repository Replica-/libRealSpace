"""mav_place.py TX TUP TZ DIST HEIGHT: put the original's player DIST m short of the target (remake axes), along its
current course, HEIGHT m above the target. Prints the player's course."""
import math
import struct
import sys
import time

sys.path.insert(0, r"D:\development\librealspace\scripts\dosbox_x")
import sc  # noqa: E402

TX, TUP, TZ, DIST, H = (float(a) for a in sys.argv[1:6])


def player_pos():
    sc.stop_v86()
    load = sc.strike_load()
    ds = load + 0x6C4C
    p = struct.unpack("<H", sc.mem("%X:5092" % ds, 2))[0]
    a = struct.unpack("<iii", sc.mem("%X:%X" % (ds, p + 0x12), 12))
    return ds, p, (a[0] / 256, a[2] / 256, -a[1] / 256)


ds, p, a = player_pos()
sc.ex("RUN")
time.sleep(1.0)
ds, p, b = player_pos()
dx, dz = b[0] - a[0], b[2] - a[2]
n = math.hypot(dx, dz)
dx, dz = dx / n, dz / n
print("course %.1f deg (x %.3f z %.3f), was at (%.0f %.0f %.0f)" % (math.degrees(math.atan2(dx, -dz)), dx, dz, *b))
X, UP, Z = TX - dx * DIST, TUP + H, TZ - dz * DIST
raw = struct.pack("<iii", int(X * 256), int(-Z * 256), int(UP * 256))
sc.ex("SM %X:%X %s" % (ds, p + 0x12, " ".join("%02X" % c for c in raw)))
sc.ex("RUN")
print("placed at (%.0f %.0f %.0f)" % (X, UP, Z))
