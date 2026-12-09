"""Read the original's HUD Mach number and its inputs (GOG): 1fa9 (end of the cockpit update) stores in the cockpit
state SI the speed |v| at +54h and Mach at +58h = speed / (DS:3268 - (DS:3268 - 296) x altitude / 11000), altitude
at +3Ch; 231c:0421 prints +58h as "%sM" (capped 9.9). This breaks at 231c:0421 (live load+131Ch), whose second
argument (near, [SP+8]) points to the word holding the cockpit state's address, and compares the stored Mach with
the formula.

    python -I mach_watch.py [SAMPLES]
"""
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402


def main():
    n = int(sys.argv[1]) if len(sys.argv) > 1 else 4
    sc.stop_v86()
    load = sc.strike_load()
    cs, ip = load + 0x131C, 0x0421
    ds = load + 0x6C4C
    s0 = struct.unpack("<i", sc.mem("%X:3268" % ds, 4))[0] / 256.0
    sc.ex("BPDEL *")
    sc.ex("BP %04X:%04X" % (cs, ip))
    sc.ex("RUN")
    print("sea-level speed of sound (DS:3268) %.2f" % s0)
    print("alt\tspeed\tmach\tformula")
    got = 0
    t0 = time.time()
    while got < n and time.time() - t0 < 60:
        time.sleep(0.3)
        r = sc.regs("CS EIP")
        time.sleep(0.03)
        if r != sc.regs("CS EIP") or r[0] != cs or (r[1] & 0xFFFF) != ip:
            continue
        ss, sp = sc.regs("SS ESP")
        pp = struct.unpack("<H", sc.mem("%X:%X" % (ss, (sp & 0xFFFF) + 8), 2))[0]
        st = struct.unpack("<H", sc.mem("%X:%X" % (ds, pp), 2))[0]
        b = sc.mem("%X:%X" % (ds, st), 0x5C)
        alt, speed, mach = (struct.unpack_from("<i", b, o)[0] / 256.0 for o in (0x3C, 0x54, 0x58))
        sos = s0 - (s0 - 296.0) * alt / 11000.0
        print("%.0f\t%.1f\t%.3f\t%.3f" % (alt, speed, mach, speed / sos if sos else 0.0), flush=True)
        got += 1
        sc.ex("RUN")
        time.sleep(2.0)
    sc.stop_v86()
    sc.ex("BPDEL *")
    sc.ex("RUN")


if __name__ == "__main__":
    main()
