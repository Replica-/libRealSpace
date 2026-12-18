"""find_near.py X Z RADIUS: scan the original's DS for objects (int32 24.8 x at +12h, y north at +16h) within RADIUS m
of (X, Z) in remake axes; print offset, vtable word and position."""
import struct
import sys

sys.path.insert(0, r"D:\development\librealspace\scripts\dosbox_x")
import sc  # noqa: E402

X, Z, R = (float(a) for a in sys.argv[1:4])
sc.stop_v86()
load = sc.strike_load()
ds = load + 0x6C4C
d = sc.mem("%X:0" % ds, 0x10000)
p = struct.unpack_from("<H", d, 0x5092)[0]
sc.ex("RUN")
for o in range(0, 0x10000 - 0x20, 2):
    x, y, z = struct.unpack_from("<iii", d, o + 0x12)
    rx, rz, up = x / 256, -y / 256, z / 256
    if abs(rx - X) < R and abs(rz - Z) < R and 0 < up < 6000:
        vt = struct.unpack_from("<H", d, o)[0]
        print("DS:%04X vt %04X (%.0f %.0f %.0f)%s" % (o, vt, rx, up, rz, " PLAYER" if o == p else ""))
