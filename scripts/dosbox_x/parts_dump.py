"""Every mission part (cast record) in the running original: id, side (+31h), flag bits (+39h: 0 active, 1 destroyed,
2 not counted by the autopilot's enemy count sub_AA4BD, 3, 4 navmap, 5 follows the autopilot) and the first bytes.
GOG's mission block is at DS:[36F2h]; its +34h is the part list (count, far pointer to 55h-byte records).

    python -I parts_dump.py
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402

sc.stop_v86()
try:
    ds = sc.strike_load() + 0x6C4C
    blk = struct.unpack("<H", sc.mem("%X:36F2" % ds, 2))[0]
    n, off, seg = struct.unpack("<HHH", sc.mem("%X:%X" % (ds, blk + 0x34), 6))
    print("mission block %04X, %d parts at %04X:%04X" % (blk, n, seg, off))
    for i in range(n):
        r = sc.mem("%X:%X" % (seg, off + i * 0x55), 0x55)
        name = r[0:8].split(b"\0")[0].decode("latin-1", "replace")
        f = r[0x39]
        bits = "".join(str(b) for b in range(6) if f & (1 << b))
        print("%2d id1B %2d w52 %5d side %02X flags %02X [%s] %-9s" % (i, r[0x1B], struct.unpack_from("<H", r, 0x52)[0], r[0x31], f, bits, name))
finally:
    sc.ex("RUN")
