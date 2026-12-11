"""Print the original's mission flags (GET FLAG / SET FLAG of the mission programs, listing sub_51106 cases 45h / 52h):
the mission block is the DS near pointer DS:36F2 (the listing word_706A0), +48h the flag count, +4Ah a far pointer to the word array.

    python -I m2_flags.py [SECONDS PERIOD]     (once, or every PERIOD s for SECONDS)
"""
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402


def read():
    sc.stop_v86()
    load = sc.strike_load()
    delta = sc.data_delta()
    ds = load + 0x6C4C
    frame = sc.frame_counter(delta)
    blk = struct.unpack("<H", sc.mem("%X:36F2" % ds, 2))[0]  # GOG DS:36F2 (FUN_5c6a_02aa), the listing word_706A0
    n = struct.unpack("<H", sc.mem("%X:%X" % (ds, blk + 0x48), 2))[0]
    off, seg = struct.unpack("<HH", sc.mem("%X:%X" % (ds, blk + 0x4A), 4))
    flags = struct.unpack("<%dH" % min(n, 32), sc.mem("%X:%X" % (seg, off), 2 * min(n, 32))) if 0 < n < 256 else ()
    sc.ex("RUN")
    return frame, blk, n, seg, off, flags


def main():
    secs = float(sys.argv[1]) if len(sys.argv) > 1 else 0
    period = float(sys.argv[2]) if len(sys.argv) > 2 else 5
    t0 = time.time()
    while True:
        frame, blk, n, seg, off, flags = read()
        print("%6.1f s frame %d block DS:%04X count %d at %04X:%04X flags %s" % (
            time.time() - t0, frame, blk, n, seg, off, " ".join(str(f) for f in flags)), flush=True)
        if time.time() - t0 >= secs:
            break
        time.sleep(period)


if __name__ == "__main__":
    main()
