"""dyndump.py SECONDS DYN [MSL]: dump the original's missile dynamics record DS:DYN (0x70 bytes) about once a second,
as hex and as int32 24.8 at every even offset that changes, with the missile object's position (DS:MSL +12h) and
the player's. Stops the game for a moment per sample.
"""
import struct
import sys
import time

sys.path.insert(0, r"D:\development\librealspace\scripts\dosbox_x")
import sc

secs = float(sys.argv[1])
dyn = int(sys.argv[2], 16)
msl = int(sys.argv[3], 16) if len(sys.argv) > 3 else None
sc.stop_v86()
load = sc.strike_load()
delta = sc.data_delta()
ds = load + 0x6C4C
sc.ex("RUN")
t0 = time.time()
while time.time() - t0 < secs:
    sc.stop_v86()
    rec = sc.mem("%X:%X" % (ds, dyn), 0x70)
    f = sc.frame_counter(delta)
    pp = struct.unpack("<H", sc.mem("%X:5092" % ds, 2))[0]
    p = struct.unpack("<iii", sc.mem("%X:%X" % (ds, pp + 0x12), 12))
    m = struct.unpack("<iii", sc.mem("%X:%X" % (ds, msl + 0x12), 12)) if msl else (0, 0, 0)
    sc.ex("RUN")
    print("frame %d player (%.0f %.0f %.0f) msl (%.0f %.0f %.0f)" % (
        f, p[0] / 256, p[2] / 256, -p[1] / 256, m[0] / 256, m[2] / 256, -m[1] / 256), flush=True)
    for row in range(0, 0x70, 0x10):
        print("  %02X: %s" % (row, rec[row:row + 0x10].hex(" ")), flush=True)
    time.sleep(1.0)
