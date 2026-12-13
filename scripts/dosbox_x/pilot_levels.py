"""Every aircraft's pilot record in the original: level (+B0h) and the ATRB bytes +B1h..+B9h (FL TH ? ? ? ? AA SM AR
in GOG's order, doc/decomp/GOG_AI_BEHAVIOURS.md "Pilot fields used"), read once from the live game (after
states.py load or in flight).

    python -I pilot_levels.py
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402
import objects  # noqa: E402
import m2_watch  # noqa: E402


def main():
    a, _ = objects.read_ds()
    rows, player = objects.objects(a, {0x25F6: "plane"})
    ds = objects._cache["load"] + 0x6C4C
    sc.stop_v86()
    try:
        for p, *_ in rows:
            o = sc.mem("%X:%X" % (ds, p), 0x60)
            poff, pseg = struct.unpack_from("<HH", o, 0x55)
            name = "PLAYER" if p == player else m2_watch.name(a, p)
            if not pseg:
                print("%04X %-10s no pilot" % (p, name))
                continue
            pil = sc.mem("%X:%X" % (pseg, poff), 0xC0)
            atrb = " ".join("%d" % b for b in pil[0xB1:0xBA])
            print("%04X %-10s level %d atrb %s" % (p, name, pil[0xB0], atrb))
    finally:
        sc.ex("RUN")


if __name__ == "__main__":
    main()
