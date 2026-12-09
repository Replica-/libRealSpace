"""Read the mass divisor the original's force sum uses (GOG 5401:070F, `lcall [bx+34h]` on the dynamics object's
[SI+2]; DX:AX = mass in whole kg) for every aircraft, at the instruction after the call (Ghidra 5401:0712 = load +
4401h), and the summed force just before the divide (DS:56A8/AC/B0 at 5401:078C).

    python -I mass_watch.py [SECONDS]
"""
import struct
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402


def main():
    secs = float(sys.argv[1]) if len(sys.argv) > 1 else 8.0
    sc.stop_v86()
    load = sc.strike_load()
    cs, ip, ip_sum = load + 0x4401, 0x0712, 0x078C
    ds = load + 0x6C4C
    sc.ex("BPDEL *")
    sc.ex("BP %04X:%04X" % (cs, ip))
    sc.ex("BP %04X:%04X" % (cs, ip_sum))
    sc.ex("RUN")
    t0 = time.time()
    last = None
    while time.time() - t0 < secs:
        time.sleep(0.15)
        r = sc.regs("CS EIP")
        time.sleep(0.05)
        if r != sc.regs("CS EIP") or r[0] != cs or (r[1] & 0xFFFF) not in (ip, ip_sum):
            continue
        si = sc.regs("ESI")[0] & 0xFFFF
        if (r[1] & 0xFFFF) == ip:
            ax, dx = sc.regs("EAX EDX")
            row = "SI %04X mass %d kg" % (si, ((dx & 0xFFFF) << 16) | (ax & 0xFFFF))
        else:
            f = [v / 256.0 for v in struct.unpack("<iii", sc.mem("%X:56A8" % ds, 12))]
            # the four summed vectors (locals, already >> 8 for the first): [bp-14h] 52e0:0af6(si+22h),
            # [bp-20h] 5401:0142, [bp-2Ch] 52e0:06b5(si+1Eh), [bp-38h] 5401:03f8
            bp = sc.regs("EBP")[0] & 0xFFFF
            ss = sc.regs("SS")[0]
            loc = sc.mem("%X:%X" % (ss, bp - 0x38), 0x38)
            parts = []
            for name, off in (("A", 0x14), ("B", 0x20), ("C", 0x2C), ("D", 0x38)):
                v = struct.unpack_from("<iii", loc, 0x38 - off)
                parts.append("%s(%.1f %.1f %.1f)" % (name, v[0] / 256.0, v[1] / 256.0, v[2] / 256.0))
            row = "SI %04X force sum %.1f %.1f %.1f  %s" % (si, f[0], f[1], f[2], " ".join(parts))
        if row != last:
            print(row, flush=True)
            last = row
        sc.ex("RUN")
    sc.stop_v86()
    sc.ex("BPDEL *")
    sc.ex("RUN")


if __name__ == "__main__":
    main()
