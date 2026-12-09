"""Read the inputs of the original's alpha command (GOG 5401:0812, live load+4401h) for the player (SI = A0ECh):
at 0A22, the return from the mass call (`lcall [bx+34h]`, DX:AX = whole kg), the locals are
    [bp-4]   the dynamic pressure q used by the command (24.8)
    [bp-16h] the load demand MAX_G * stick / 16 (/3 pushing)       [bp-2Eh] cos(pitch), negated upside down
    [bp-36h] the sum of both (var38)                                [bp-20h] -(wing incidence) [- flap increment]
and [SI+66h] is the lift gain, DS:2D8F g (stored negative). The command itself lands in [SI+16h].
The debugger only stops at block starts, so this breaks at the return point. Samples hands off, then with the
pull key held.

    python -I alpha_watch.py [SAMPLES_EACH]
"""
import math
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402


def s32(x):
    return x - 2 ** 32 if x >= 2 ** 31 else x


def main():
    n_each = int(sys.argv[1]) if len(sys.argv) > 1 else 4
    sc.stop_v86()
    load = sc.strike_load()
    cs, ip = load + 0x4401, 0x0A22
    ds = load + 0x6C4C
    g = s32(struct.unpack("<I", sc.mem("%X:2D8F" % ds, 4))[0]) / 256.0
    sc.ex("BPDEL *")
    sc.ex("BP %04X:%04X" % (cs, ip))
    sc.ex("RUN")
    print("phase\talt\tspeed\tq\tmass\tlift_gain\tdemand\tcos\tvar38\tbase\talpha_per_G\tcmd_prev")
    for phase in ("hands-off", "pull"):
        if phase == "pull":
            sc.stop_v86()
            sc.ex("OUTP 64 D2")
            sc.ex("OUTP 60 50")
            sc.ex("RUN")
        got = 0
        t0 = time.time()
        while got < n_each and time.time() - t0 < 30:
            time.sleep(0.15)
            r = sc.regs("CS EIP")
            time.sleep(0.03)
            if r != sc.regs("CS EIP") or r[0] != cs or (r[1] & 0xFFFF) != ip:
                continue
            ax, dx, si, bp = sc.regs("EAX EDX ESI EBP")
            si &= 0xFFFF
            bp &= 0xFFFF
            if si != 0xA0EC:
                sc.ex("RUN")
                continue
            ss = sc.regs("SS")[0]
            loc = sc.mem("%X:%X" % (ss, bp - 0x40), 0x40)

            def l(off):
                return struct.unpack_from("<i", loc, 0x40 - off)[0] / 256.0

            mass = ((dx & 0xFFFF) << 16) | (ax & 0xFFFF)
            blk = sc.mem("%X:%X" % (ds, si), 0x70)
            lg = struct.unpack_from("<i", blk, 0x66)[0] / 256.0
            cmd = struct.unpack_from("<i", blk, 0x16)[0] / 256.0
            q = l(4)
            per_g = -(mass / q / lg * 1.5 * g) if q and lg else 0.0
            b = sc.mem("%X:CA98" % ds, 0x14)
            alt = struct.unpack_from("<i", b, 0)[0] / 256.0
            vel = [x / 256.0 for x in struct.unpack_from("<iii", b, 8)]
            speed = math.sqrt(sum(c * c for c in vel))
            print("%s\t%.0f\t%.1f\t%.1f\t%d\t%.4f\t%.3f\t%.3f\t%.3f\t%.3f\t%.4f\t%.3f" % (
                phase, alt, speed, q, mass, lg, l(0x16), l(0x2E), l(0x36), l(0x20), per_g, cmd), flush=True)
            got += 1
            sc.ex("RUN")
    sc.stop_v86()
    sc.ex("BPDEL *")
    sc.ex("OUTP 64 D2")
    sc.ex("OUTP 60 D0")
    sc.ex("RUN")
    print("g = %.4f" % g)


if __name__ == "__main__":
    main()
