"""Find DS words equal to a value (a near pointer) and dump the memory around each hit as 24.8 dwords.

    python -I dump_near.py VALUE_HEX [BEFORE_HEX] [AFTER_HEX]
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402


def main():
    value = int(sys.argv[1], 16)
    before = int(sys.argv[2], 16) if len(sys.argv) > 2 else 0x10
    after = int(sys.argv[3], 16) if len(sys.argv) > 3 else 0x40
    sc.stop_v86()
    ds = sc.strike_load() + 0x6C4C
    seg = sc.mem("%X:0" % ds, 0x10000)
    sc.ex("RUN")
    for off in range(0, 0x10000 - 1):
        if struct.unpack_from("<H", seg, off)[0] == value:
            lo, hi = max(0, off - before), min(0x10000, off + after)
            print("DS:%04X" % off)
            for a in range(lo, hi, 4):
                (d,) = struct.unpack_from("<i", seg, a)
                print("  +%-5X DS:%04X  %08X  %12.3f" % (a - off, a, d & 0xFFFFFFFF, d / 256.0))


if __name__ == "__main__":
    main()
