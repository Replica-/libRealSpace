"""Find the player's stick variables in the original: hold a key, snapshot DS, release, snapshot again, and list
the words that went from a held value (|v| >= 8, or 24.8 equivalents) to 0.

    python -I find_stick.py [SCANCODE_HEX]     (default 50h, Down arrow = pull)
"""
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402


def snap(ds):
    sc.stop_v86()
    s = sc.mem("%X:0" % ds, 0x10000)
    sc.ex("RUN")
    return s


def main():
    code = int(sys.argv[1], 16) if len(sys.argv) > 1 else 0x50
    sc.stop_v86()
    ds = sc.strike_load() + 0x6C4C
    sc.ex("RUN")
    before = snap(ds)
    sc.ex("OUTP 64 D2")
    sc.ex("OUTP 60 %02X" % code)
    time.sleep(1.5)
    held = snap(ds)
    sc.ex("OUTP 64 D2")
    sc.ex("OUTP 60 %02X" % (code | 0x80))
    time.sleep(0.8)
    after = snap(ds)
    for off in range(0, 0x10000 - 1, 1):
        b = struct.unpack_from("<h", before, off)[0]
        h = struct.unpack_from("<h", held, off)[0]
        a = struct.unpack_from("<h", after, off)[0]
        if b == a and h != b and abs(h - b) >= 4 and not (0xFC00 <= off < 0x10000):
            print("DS:%04X before %d held %d after %d" % (off, b, h, a))


if __name__ == "__main__":
    main()
