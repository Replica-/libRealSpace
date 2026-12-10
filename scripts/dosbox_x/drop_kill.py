"""Kill aircraft in the running original by dropping them under the ground (the game's own terrain crash then
destroys them, as campaign_check's kill weapon does in the remake). Writes the object's height (+1Ah, int32 24.8,
z up) to -1000 m, runs 2 s and reports each object's vtable (25F6 = still a plane) and height.
Not reliable: in MISN-1C three MiGs died (vtable 130E or 0) but one pulled up from under the ground and kept flying;
move such a plane far away instead (write +12h).

    python -I drop_kill.py DS_OBJ [DS_OBJ ...]      (offsets in hex, from objects.py)
"""
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402


def main():
    objs = [int(a, 16) for a in sys.argv[1:]]
    sc.stop_v86()
    ds = sc.strike_load() + 0x6C4C
    for o in objs:
        before = struct.unpack("<i", sc.mem("%X:%X" % (ds, o + 0x1A), 4))[0] / 256.0
        sc.ex("SM %X:%X %s" % (ds, o + 0x1A, " ".join("%02X" % c for c in struct.pack("<i", -1000 * 256))))
        print("DS:%04X height %.0f -> -1000" % (o, before))
    sc.ex("RUN")
    time.sleep(2.0)
    sc.stop_v86()
    for o in objs:
        vt, = struct.unpack("<H", sc.mem("%X:%X" % (ds, o), 2))
        h = struct.unpack("<i", sc.mem("%X:%X" % (ds, o + 0x1A), 4))[0] / 256.0
        print("DS:%04X after 2 s: vtable %04X height %.0f" % (o, vt, h))
    sc.ex("RUN")


if __name__ == "__main__":
    main()
