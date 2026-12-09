"""Hold the pull key (full stick after the keyboard ramp) for some seconds in the flying original and sample the
player's velocity (DS:CAA0, MISN-1A) and position with the frame counter; prints flight path angle and speed.

    python -I pull_test.py OUT.tsv [HOLD_SECONDS]
"""
import math
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402


def main():
    out = open(sys.argv[1], "w")
    hold = float(sys.argv[2]) if len(sys.argv) > 2 else 3.0
    sc.stop_v86()
    load = sc.strike_load()
    delta = sc.data_delta()
    ds = load + 0x6C4C
    sc.ex("RUN")
    out.write("frame\tstep\talt\tspeed\tgamma\tkey\n")

    def sample(key):
        sc.stop_v86()
        f = sc.frame_counter(delta)
        step = struct.unpack("<i", sc.phys(0x70458 + delta, 4))[0] / 256.0
        b = sc.mem("%X:CA98" % ds, 0x14)
        alt = struct.unpack_from("<i", b, 0)[0] / 256.0
        vx, vy, vz = (x / 256.0 for x in struct.unpack_from("<iii", b, 8))
        sc.ex("RUN")
        spd = math.sqrt(vx * vx + vy * vy + vz * vz)
        gamma = math.degrees(math.asin(vz / spd)) if spd > 0 else 0.0
        row = "%d\t%.4f\t%.1f\t%.1f\t%.2f\t%s" % (f, step, alt, spd, gamma, key)
        out.write(row + "\n")
        print(row, flush=True)
        time.sleep(0.25)  # let the game run between stops

    for _ in range(3):
        sample("-")
    sc.ex("OUTP 64 D2")
    sc.ex("OUTP 60 50")
    t0 = time.time()
    while time.time() - t0 < hold:
        sample("pull")
    sc.ex("OUTP 64 D2")
    sc.ex("OUTP 60 D0")
    for _ in range(6):
        sample("-")
    out.close()


if __name__ == "__main__":
    main()
