"""misstgt.py SECONDS: for each live missile object (vtable 2842h) in the original's DS, find its MISS dynamics
record (a word equal to the missile's pointer at +2) and print the tracked object (+35h near pointer) and the
missile's +55h target handle, against the player's pointer DS:[5092h]. Stops the game at each sample.
"""
import struct
import sys
import time

sys.path.insert(0, r"D:\development\librealspace\scripts\dosbox_x")
import sc

secs = float(sys.argv[1])
sc.stop_v86()
load = sc.strike_load()
delta = sc.data_delta()
ds = load + 0x6C4C
sc.ex("RUN")
t0 = time.time()
while time.time() - t0 < secs:
    sc.stop_v86()
    d = sc.mem("%X:0" % ds, 0x10000)
    frame = sc.frame_counter(delta)
    sc.ex("RUN")
    w = lambda o: struct.unpack_from("<H", d, o)[0]
    player = w(0x5092)
    out = []
    for m in range(0, 0x10000 - 0x60, 2):
        if w(m) != 0x2842:
            continue
        x, y, z = (v / 256.0 for v in struct.unpack_from("<iii", d, m + 0x12))
        if abs(x) > 300000 or abs(y) > 300000 or z < 0 or z > 20000:
            continue
        dyn = [o - 2 for o in range(2, 0x10000 - 0x40, 2) if w(o) == m]
        info = []
        for r in dyn:
            t = w(r + 0x35)
            info.append("dyn %04X +35h %04X%s" % (r, t, " PLAYER" if t == player else ""))
        out.append("missile %04X (%.0f %.0f %.0f) +55h %04X  %s" % (m, x, z, -y, w(m + 0x55), "; ".join(info)))
    print("frame %d player %04X +55h %04X | %s" % (frame, player, w(player + 0x55), " | ".join(out)), flush=True)
    time.sleep(1.0)
