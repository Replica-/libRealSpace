"""Print the ASCII strings in every AI plane's pilot block (object +55h far pointer, 200h bytes) and in what the
pilot's first far pointers lead to: used to find which pilot (profile) the original cast for TEAM0.

    python -I pilot_strings.py
"""
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402
import objects  # noqa: E402
import m2_watch  # noqa: E402


def strings(b, n=4):
    return [(m.start(), m.group().decode("latin-1")) for m in re.finditer(rb"[ -~]{%d,}" % n, b)]


def main():
    a, frame = objects.read_ds()
    rows, player = objects.objects(a, {0x25F6: "plane"})
    ds = objects._cache["load"] + 0x6C4C
    sc.stop_v86()
    try:
        for p, *_ in rows:
            if p == player:
                continue
            o = sc.mem("%X:%X" % (ds, p), 0x60)
            poff, pseg = struct.unpack_from("<HH", o, 0x55)
            print("%04X %s pilot %04X:%04X" % (p, m2_watch.name(a, p), pseg, poff))
            if not pseg:
                continue
            pil = sc.mem("%X:%X" % (pseg, poff), 0x200)
            print("   pilot strings:", strings(pil))
            for off in range(0, 0x200, 2):
                fo, fs = struct.unpack_from("<HH", pil, off) if off + 4 <= 0x200 else (0, 0)
                if fs > 0x1000 and fo < 0xFFF0:
                    s = strings(sc.mem("%X:%X" % (fs, fo), 0x40))
                    if s:
                        print("   +%03X -> %04X:%04X %s" % (off, fs, fo, s))
    finally:
        sc.ex("RUN")


if __name__ == "__main__":
    main()
