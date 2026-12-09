"""Dump the original's two data segments (GOG image segments 6C4C and 712D, Ghidra 7C4C / 812D) to files.

    python -I dump_ds.py OUT_PREFIX      writes OUT_PREFIX_6c4c.bin and OUT_PREFIX_712d.bin (64 KB each)
Prints the load segment and the game's frame counter.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402


def main():
    prefix = sys.argv[1]
    sc.stop_v86()
    load = sc.strike_load()
    delta = sc.data_delta()
    print("load %04X frame %d" % (load, sc.frame_counter(delta)))
    for seg in (0x6C4C, 0x712D):
        data = b""
        for off in range(0, 0x10000, 0x4000):
            data += sc.mem("%X:%X" % (load + seg, off), 0x4000)
        with open("%s_%04x.bin" % (prefix, seg), "wb") as f:
            f.write(data)
    sc.ex("RUN")


if __name__ == "__main__":
    main()
