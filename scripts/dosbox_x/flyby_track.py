"""Track the original's autopilot fly-by (MISN-1A): on every whoosh test (GOG 67d1:0429, every 4th frame), the view
object (DS:572F, Ghidra DAT_812d_091f), its position (+14h, 24.8) and the positions (+12h) of the player (DS:5092)
and of every other object given on the command line. Start the game first (start.py MISN-1A).

    python -I flyby_track.py [SECONDS] [OBJ...]      OBJ: DS offsets in hex, e.g. 9F24 (STERN)
"""
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402

FUNC = 0x0429


def vec(seg, off):
    x, y, z = struct.unpack("<iii", sc.mem("%X:%X" % (seg, off), 12))
    return x / 256.0, y / 256.0, z / 256.0


def main():
    window = float(sys.argv[1]) if len(sys.argv) > 1 else 8.0
    others = [int(a, 16) for a in sys.argv[2:]]
    while True:
        try:
            sc.stop_v86()
            delta = sc.data_delta()
            if delta is not None and sc.frame_counter(delta) > 0:
                break
        except Exception:
            pass
        try:
            sc.ex("RUN")
        except Exception:
            pass
        time.sleep(1)
    load = sc.strike_load()
    ds = load + 0x6C4C
    cs = load + 0x57D1
    sc.ex("RUN")
    t0 = time.time()
    for at, code, hold in ((4, 0x0B, 0.15), (18, 0x50, 2.0), (23, 0x26, 0.15)):
        while time.time() - t0 < at:
            time.sleep(0.2)
        sc.key(code, hold)
    while time.time() - t0 < 39:
        time.sleep(0.2)
    sc.stop_v86()
    player = struct.unpack("<H", sc.mem("%X:%X" % (ds, 0x5092), 2))[0]
    sc.ex("BP %04X:%04X" % (cs, FUNC))
    sc.ex("RUN")
    sc.key(0x1E)  # A: autopilot
    t1 = time.time()
    last = None
    while time.time() - t1 < window:
        time.sleep(0.05)
        r = sc.ex("EV CS EIP")[-1].split()
        time.sleep(0.03)
        if r != sc.ex("EV CS EIP")[-1].split() or int(r[0], 16) != cs or (int(r[1], 16) & 0xFFFF) != FUNC:
            continue
        f = sc.frame_counter(sc.data_delta())
        if f == last:
            sc.ex("RUN")
            continue
        last = f
        view = struct.unpack("<H", sc.mem("%X:%X" % (ds, 0x572F), 2))[0]
        cam = vec(ds, view + 0x14) if view else (0, 0, 0)
        line = "frame %d view %04X cam %.0f %.0f %.0f player %.0f %.0f %.0f" % ((f, view) + cam + vec(ds, player + 0x12))
        for o in others:
            p = vec(ds, o + 0x12)
            d = sum((a - b) ** 2 for a, b in zip(p, cam)) ** 0.5
            line += " | %04X %.0f %.0f %.0f d=%.0f" % ((o,) + p + (d,))
        print(line, flush=True)
        sc.ex("RUN")
    sc.stop_v86()
    sc.ex("BPDEL *")
    sc.ex("RUN")


if __name__ == "__main__":
    main()
