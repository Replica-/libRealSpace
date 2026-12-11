"""Print the name string of the original's objects (object +1Eh is a near pointer to it, e.g. "MIG28CA0",
"F-169F7E"; MISN-5A's TU-20s have an empty one).

    python -I obj_names.py DS_OBJ [DS_OBJ ...]      (offsets in hex, from objects.py)
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402


def main():
    sc.stop_v86()
    ds = sc.strike_load() + 0x6C4C
    for a in sys.argv[1:]:
        o = int(a, 16)
        p = struct.unpack("<H", sc.mem("%X:%X" % (ds, o + 0x1E), 2))[0]
        print(a, sc.mem("%X:%X" % (ds, p), 12).split(b"\0")[0].decode("latin-1"))
    sc.ex("RUN")


if __name__ == "__main__":
    main()
