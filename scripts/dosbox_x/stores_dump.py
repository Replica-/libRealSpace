"""Dump an aircraft's weapon controls in the original (GAPS 45): its stores list and its stations.

    python -I stores_dump.py OBJ [OBJ...]      OBJ = the object's DS offset in hex (fight_log.py's names, e.g. 9AB4)

The object's +55h is its pilot (far), the pilot's +D4h its weapon controls (far). In the controls (4922:28c4 /
287e, 4be1:1b46): +00 current station index, +14h stations (far, 12h bytes each: +00 the weapon's definition (far),
its +4Bh type bit and +4Fh seeker), +1Ch station count, +20h the lock, +34h stores (far, 23h bytes each: +0Dh type
bit, +13h count), +38h store count.
"""
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import sc  # noqa: E402


def far(blob, off):
    o, s = struct.unpack_from("<HH", blob, off)
    return s, o


def dump(obj):
    load = sc.strike_load()
    ds = load + 0x6C4C
    o = sc.mem("%X:%X" % (ds, obj), 0x60)
    ps, po = far(o, 0x55)
    pilot = sc.mem("%X:%X" % (ps, po), 0x100)
    cs_, co = far(pilot, 0xD4)
    ctl = sc.mem("%X:%X" % (cs_, co), 0x40)
    print("object %04X pilot %04X:%04X controls %04X:%04X" % (obj, ps, po, cs_, co))
    print("  current station %d  lock %04X  raw %s" % (struct.unpack_from("<H", ctl, 0)[0],
                                                    struct.unpack_from("<H", ctl, 0x20)[0], ctl.hex()))
    ss, so = far(ctl, 0x14)
    n = struct.unpack_from("<H", ctl, 0x1C)[0]
    for i in range(min(n, 12)):
        st = sc.mem("%X:%X" % (ss, so + 0x12 * i), 0x12)
        dseg, doff = far(st, 0)
        typ = seek = 0
        if dseg or doff:
            d = sc.mem("%X:%X" % (dseg, doff), 0x50)
            typ, seek = struct.unpack_from("<H", d, 0x4B)[0], d[0x4F]
        print("  station %d def %04X:%04X type %04X seeker %d raw %s" % (i, dseg, doff, typ, seek, st.hex()))
    ts, to = far(ctl, 0x34)
    n = struct.unpack_from("<H", ctl, 0x38)[0]
    for i in range(min(n, 12)):
        e = sc.mem("%X:%X" % (ts, to + 0x23 * i), 0x23)
        print("  store %d type %04X count %d raw %s" % (i, struct.unpack_from("<H", e, 0x0D)[0],
                                                     struct.unpack_from("<h", e, 0x13)[0], e.hex()))


def main():
    sc.stop_v86()
    try:
        for a in sys.argv[1:]:
            dump(int(a, 16))
    finally:
        sc.ex("RUN")


if __name__ == "__main__":
    main()
