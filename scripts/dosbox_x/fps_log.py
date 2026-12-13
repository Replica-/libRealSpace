"""The original's frame times, every frame, without stopping it: a logging breakpoint at the end of the frame timer
(GOG 5b34:050f, at the return point after its call 5c6a:2f8c, once it has set DS:322B = frames a second, clamped 2..25, and DS:322F = 1/322B truncated to 1/256 s).
The time t (emulated ms) places each frame in the flight.

    python -I fps_log.py SECONDS OUT.txt        (the game must be flying)

OUT lines: t (emulated ms), 322B, 322F (n/256). Prints the 322F spread.
"""
import collections
import os
import struct
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import sc  # noqa: E402
import bplog  # noqa: E402


def main():
    secs, path = float(sys.argv[1]), sys.argv[2]
    sc.stop_v86()
    load = sc.strike_load()
    sc.ex("RUN")
    ds = load + 0x6C4C
    bplog.open_log()
    rd = bplog.Reader(from_start=True)
    # the return point after the frame timer's only call (5c6a:2f8c, CALLF 5b34:050f): reached once per frame
    bp_id = bplog.add("%X:2F91" % (load + 0x4C6A), "M=%X:3228,10" % ds)
    rows = []
    t0 = time.time()
    with open(path, "w") as out:
        while time.time() - t0 < secs:
            for r in rd.lines():
                m = r["mem"]
                if not m or m[0] is None:
                    continue
                g = m[0][2]
                b, f = struct.unpack_from("<i", g, 3)[0] / 256.0, struct.unpack_from("<i", g, 7)[0]
                rows.append((r["t"], b, f))
                out.write("t %.1f 322B %.3f 322F %d\n" % (r["t"], b, f))
            time.sleep(0.5)
    sc.stop_v86()
    bplog.delete(bp_id)
    sc.ex("RUN")
    if not rows:
        print("no hits")
        return 1
    per_f = collections.Counter(f for _, _, f in rows)
    span = (rows[-1][0] - rows[0][0]) / 1000.0
    kept = sum(b * f / 256.0 for _, b, f in rows) / len(rows)
    print("%d frames over %.1f s emulated: %.2f frames/s; mean 322B %.2f, mean kept %.4f" % (
        len(rows), span, len(rows) / max(span, 1e-6), sum(b for _, b, _ in rows) / len(rows), kept))
    print("322F spread: " + ", ".join("%d/256 x%d" % kv for kv in sorted(per_f.items())))
    return 0


if __name__ == "__main__":
    sys.exit(main())
