"""Hold the pull key in the flying original and sample, at the force sum (GOG 5401:078C), the angle of attack (from
the drag vector in body axes), the load factor (lift / weight), the speed and the height (MISN-1A player, DS:CA98).

    python -I pitch_watch.py SECONDS [OUT.tsv]
"""
import math
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402


def main():
    secs = float(sys.argv[1])
    out = open(sys.argv[2], "w") if len(sys.argv) > 2 else None
    sc.stop_v86()
    load = sc.strike_load()
    cs, ip_mass, ip_sum = load + 0x4401, 0x0712, 0x078C
    ds = load + 0x6C4C
    sc.ex("BPDEL *")
    sc.ex("BP %04X:%04X" % (cs, ip_sum))
    sc.ex("OUTP 64 D2")
    sc.ex("OUTP 60 50")
    sc.ex("RUN")
    header = "alt\tspeed\talpha\tG\tlift_kN\tdrag_kN"
    print(header, flush=True)
    if out:
        out.write(header + "\n")
    mass = 15600.0
    t0 = time.time()
    while time.time() - t0 < secs:
        time.sleep(0.3)
        r = sc.regs("CS EIP")
        time.sleep(0.05)
        if r != sc.regs("CS EIP") or r[0] != cs or (r[1] & 0xFFFF) != ip_sum:
            continue
        bp = sc.regs("EBP")[0] & 0xFFFF
        ss = sc.regs("SS")[0]
        loc = sc.mem("%X:%X" % (ss, bp - 0x38), 0x38)
        lift = [v / 256.0 for v in struct.unpack_from("<iii", loc, 0x38 - 0x20)]
        drag = [v / 256.0 for v in struct.unpack_from("<iii", loc, 0x38 - 0x38)]
        b = sc.mem("%X:CA98" % ds, 0x14)
        alt = struct.unpack_from("<i", b, 0)[0] / 256.0
        vel = [x / 256.0 for x in struct.unpack_from("<iii", b, 8)]
        speed = math.sqrt(sum(c * c for c in vel))
        alpha = math.degrees(math.atan2(drag[2], -drag[1])) if drag[1] else 0.0
        lift_n = math.sqrt(sum(c * c for c in lift)) * 256.0
        drag_n = math.sqrt(sum(c * c for c in drag)) * 256.0
        row = "%.0f\t%.1f\t%.2f\t%.2f\t%.1f\t%.1f" % (alt, speed, alpha, lift_n / (mass * 9.81), lift_n / 1000,
                                                      drag_n / 1000)
        print(row, flush=True)
        if out:
            out.write(row + "\n")
        sc.ex("RUN")
    sc.stop_v86()
    sc.ex("BPDEL *")
    sc.ex("OUTP 64 D2")
    sc.ex("OUTP 60 D0")
    sc.ex("RUN")
    if out:
        out.close()


if __name__ == "__main__":
    main()
