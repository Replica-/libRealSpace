"""Where the leader nose that the formation guidance reads (1911:17f2, vtable +3Ch -> +0Ch, [bp-52h]) lives, and the
length of the matrix rows around it. Breaks once at 1911:21a8 for wingman WING, then searches the leader's object
(DS) and its flight block (+51h) for the nose's three int32 values and prints the 3x3 block that holds them.

    python -I nose_find.py WING
"""
import math
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402


def main():
    wing = int(sys.argv[1], 16)
    sc.stop_v86()
    load = sc.strike_load()
    ds = load + 0x6C4C
    cs, ip = load + 0x0911, 0x21A8
    sc.ex("BPDEL *")
    sc.ex("BP %04X:%04X" % (cs, ip))
    sc.ex("RUN")
    t0 = time.time()
    while time.time() - t0 < 60:
        time.sleep(0.05)
        r = sc.regs("CS EIP")
        if (r[0], r[1] & 0xFFFF) != (cs, ip) or r != sc.regs("CS EIP"):
            continue
        ss, bp = sc.regs("SS EBP")
        bp &= 0xFFFF
        frame = sc.mem("%X:%X" % (ss, bp - 0xC0), 0xCC)
        p_off, p_seg = struct.unpack_from("<HH", frame, 0xC6)
        pil = sc.mem("%X:%X" % (p_seg, p_off), 0x200)
        if struct.unpack_from("<H", pil, 0xD2)[0] != wing:
            sc.ex("BPDEL *")
            sc.ex("RUN")
            time.sleep(0.01)
            sc.stop_v86()
            sc.ex("BP %04X:%04X" % (cs, ip))
            sc.ex("RUN")
            continue
        lobj = struct.unpack_from("<H", pil, 0x132)[0]
        for name, base in (("leader nose [bp-52h]", 0xC0 - 0x52), ("own nose [bp-5Eh]", 0xC0 - 0x5E)):
            nose = struct.unpack_from("<iii", frame, base)
            print("%s: %s = (%.4f %.4f %.4f) |%.4f|" % (name, nose, *(v / 256 for v in nose),
                                                      math.sqrt(sum((v / 256) ** 2 for v in nose))))
        nose = struct.unpack_from("<iii", frame, 0xC0 - 0x52)
        needle = struct.pack("<iii", *nose)
        lo = sc.mem("%X:%X" % (ds, lobj), 0x100)
        blk = struct.unpack_from("<H", lo, 0x51)[0]
        for what, seg, off in (("leader object", ds, lobj), ("leader block", ds, blk)):
            data = sc.mem("%X:%X" % (seg, off), 0x400)
            at = data.find(needle)
            print("%s %04X: nose at +%s" % (what, off, ("%Xh" % at) if at >= 0 else "not found"))
            if at >= 0:
                for row in range(-3, 6):
                    o = at + 12 * row
                    if 0 <= o <= len(data) - 12:
                        v = [x / 256 for x in struct.unpack_from("<iii", data, o)]
                        print("   +%03Xh (%9.4f %9.4f %9.4f) |%.4f|" % (o, *v, math.sqrt(sum(c * c for c in v))))
        break
    sc.stop_v86()
    sc.ex("BPDEL *")
    sc.ex("RUN")


if __name__ == "__main__":
    main()
