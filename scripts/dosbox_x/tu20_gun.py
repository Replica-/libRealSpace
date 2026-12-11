"""Gun a target in the running original: every cycle the target object is put 250 m ahead of the player along
the player's flight path (the last two player positions) and the fire key (Space, scan code 39h) is held. Ends when
the target's vtable stops being an aircraft's (25F6h) or after SECONDS. Logs each cycle's game frame and the
number of missile objects (vtable 2842h) in DS, so a kill by a missile instead of the gun shows.

    python -I tu20_gun.py SECONDS DS_OBJ [AHEAD_M]      (DS_OBJ in hex, from objects.py)
"""
import math
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402

PLANE_VT = 0x25F6
MISSILE_VT = 0x2842


def main():
    secs = float(sys.argv[1])
    obj = int(sys.argv[2], 16)
    ahead = float(sys.argv[3]) if len(sys.argv) > 3 else 250.0
    sc.stop_v86()
    load = sc.strike_load()
    delta = sc.data_delta()
    ds = load + 0x6C4C

    def player_pos():
        p = struct.unpack("<H", sc.mem("%X:5092" % ds, 2))[0]
        return p, struct.unpack("<iii", sc.mem("%X:%X" % (ds, p + 0x12), 12))

    _, prev = player_pos()
    sc.ex("RUN")
    time.sleep(0.4)
    t0 = time.time()
    cycles = 0
    while time.time() - t0 < secs:
        sc.stop_v86()
        d = sc.mem("%X:0" % ds, 0x10000)
        frame = sc.frame_counter(delta)
        vt = struct.unpack_from("<H", d, obj)[0]
        missiles = sum(1 for off in range(0, 0x10000 - 2, 2) if struct.unpack_from("<H", d, off)[0] == MISSILE_VT)
        if vt != PLANE_VT:
            print("%6.1f s frame %d: target vtable %04X (down) after %d cycles, missiles in DS %d"
                  % (time.time() - t0, frame, vt, cycles, missiles), flush=True)
            sc.ex("RUN")
            return
        _, cur = player_pos()
        v = [cur[i] - prev[i] for i in range(3)]
        n = math.sqrt(sum(c * c for c in v)) or 1.0
        target = [int(cur[i] + v[i] / n * ahead * 256) for i in range(3)]
        sc.ex("SM %X:%X %s" % (ds, obj + 0x12, " ".join("%02X" % c for c in struct.pack("<iii", *target))))
        prev = cur
        sc.ex("RUN")
        sc.key(0x39, 0.3)
        cycles += 1
        if cycles % 10 == 0:
            print("%6.1f s frame %d: cycle %d, missiles in DS %d" % (time.time() - t0, frame, cycles, missiles),
                  flush=True)
    print("target still up after %d cycles" % cycles, flush=True)


if __name__ == "__main__":
    main()
