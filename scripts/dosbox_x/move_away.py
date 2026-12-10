"""Move aircraft of the running original far out of the fight (a dependable stand-in for a kill: drop_kill.py's
terrain crash does not always take): adds 500 km to the object's x (+12h, int32 24.8) and puts it at 4000 m.

    python -I move_away.py DS_OBJ [DS_OBJ ...]      (offsets in hex, from objects.py)
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402


def main():
    sc.stop_v86()
    ds = sc.strike_load() + 0x6C4C
    for i, a in enumerate(sys.argv[1:]):
        o = int(a, 16)
        x, y, z = struct.unpack("<iii", sc.mem("%X:%X" % (ds, o + 0x12), 12))
        x += (500000 + 20000 * i) * 256
        z = 4000 * 256
        sc.ex("SM %X:%X %s" % (ds, o + 0x12, " ".join("%02X" % c for c in struct.pack("<iii", x, y, z))))
        print("DS:%04X moved to x %.0f" % (o, x / 256.0))
    sc.ex("RUN")


if __name__ == "__main__":
    main()
