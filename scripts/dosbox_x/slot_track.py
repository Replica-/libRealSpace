"""Where the original's wingmen fly relative to the player (MISN-1A): each sample prints the offset of the given DS
objects in the player's frame (ahead along the player's track over the last sample, side to the right, up), in
metres. Flies misn1a_combat.STEPS up to (not including) step N first, then samples.

    python -I slot_track.py STEPS_TO_RUN SECONDS PERIOD DS_PTR...    e.g. slot_track.py 3 15 1 9F24 90C0
"""
import math
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402
import misn1a_combat  # noqa: E402


def positions(ds, ptrs):
    out = {}
    for p in ptrs:
        b = sc.mem("%X:%X" % (ds, p + 0x12), 12)
        x, y, z = (v / 256.0 for v in struct.unpack("<iii", b))
        out[p] = (x, z, -y)  # remake axes: x, up, -north
    return out


def main():
    nsteps, secs, period = int(sys.argv[1]), float(sys.argv[2]), float(sys.argv[3])
    ptrs = [int(x, 16) for x in sys.argv[4:]]
    misn1a_combat.STEPS = misn1a_combat.STEPS[:nsteps]
    misn1a_combat.main()
    sc.stop_v86()
    load = sc.strike_load()
    ds = load + 0x6C4C
    delta = sc.data_delta()
    player = struct.unpack("<H", sc.mem("%X:5092" % ds, 2))[0]
    sc.ex("RUN")
    last = None
    t0 = time.time()
    while time.time() - t0 < secs:
        time.sleep(period)
        sc.stop_v86()
        f = sc.frame_counter(delta)
        pos = positions(ds, ptrs + [player])
        sc.ex("RUN")
        P = pos[player]
        if last is not None:
            n = [P[k] - last[k] for k in range(3)]
            h = math.hypot(n[0], n[2])
            if h > 0:
                nx, nz = n[0] / h, n[2] / h
                cells = []
                for p in ptrs:
                    r = [pos[p][k] - P[k] for k in range(3)]
                    ahead = r[0] * nx + r[2] * nz
                    side = r[0] * -nz + r[2] * nx  # right of the track (remake axes: z is south)
                    cells.append("%04X ahead %6.0f side %6.0f up %5.0f" % (p, ahead, side, r[1]))
                print("frame %d  " % f + "  ".join(cells), flush=True)
        last = P


if __name__ == "__main__":
    main()
