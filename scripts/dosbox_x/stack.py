"""Where the original game is: stop it in V86 mode and walk the BP chain (far frames: [bp] old bp, [bp+2] ip,
[bp+4] cs). Addresses are also given as offsets in the GOG STRIKE.EXE load image (not strike.asm addresses).

    python scripts/dosbox_x/stack.py [samples]
"""
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402


def main():
    n = int(sys.argv[1]) if len(sys.argv) > 1 else 1
    sc.stop_v86()
    load = sc.strike_load()
    sc.ex("RUN")

    def where(cs, ip):
        p = cs * 16 + ip
        return "image %05X" % (p - load * 16) if load and 0 <= p - load * 16 < 0xB0000 else "outside STRIKE"

    for _ in range(n):
        sc.stop_v86()
        cs, ip, ss, bp = sc.regs("CS EIP SS EBP")
        print("at %04x:%04x %s" % (cs, ip, where(cs, ip)))
        bp &= 0xFFFF
        for _depth in range(12):
            if bp == 0:
                break
            old, rip, rcs = struct.unpack("<3H", sc.mem("%X:%X" % (ss, bp), 6))
            print("   %04x:%04x %s" % (rcs, rip, where(rcs, rip)))
            if old <= bp:
                break
            bp = old
        sc.ex("RUN")
        time.sleep(0.5)


main()
