"""The original's frame rate (DS:322B, DS:322F) and a wingman's distance to its formation slot at every formation step
(GOG 1911:17f2's return point 1911:21a8, as form_probe.py), with a logging breakpoint: the game is not stopped, so
the frame rate is the game's own (form_probe.py's breaks slow it to ~20 frames a second).

    python -I fps_slot_log.py WING SECONDS [OUT.txt]      e.g. fps_slot_log.py 9F3E 120

The game must be flying (after m3c_watch.py's keys). Prints the frame-rate spread, the mean of 322B x 322F (the
share of each step the wingman keeps), and the slot distance at the start and end.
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
    wing, secs = int(sys.argv[1], 16), float(sys.argv[2])
    out = open(sys.argv[3], "w") if len(sys.argv) > 3 else None
    sc.stop_v86()
    load = sc.strike_load()
    sc.ex("RUN")
    ds = load + 0x6C4C
    bplog.open_log()
    rd = bplog.Reader(from_start=True)
    # 17f2's frame: [bp+6] far pointer to the pilot (pilot +D2h = the wingman object), [bp-14h] slot distance (24.8)
    bp_id = bplog.add("%X:21A8" % (load + 0x0911), "IFW=@SS:BP+6.D2,%X" % wing, "M=%X:3228,10" % ds,
                      "M=SS:BP-14,4")
    rows = []
    t0 = time.time()
    while time.time() - t0 < secs:
        for r in rd.lines():
            m = r["mem"]
            if len(m) < 2 or m[0] is None or m[1] is None:
                continue
            g = m[0][2]
            b, f = struct.unpack_from("<i", g, 3)[0] / 256.0, struct.unpack_from("<i", g, 7)[0]
            dist = struct.unpack("<i", m[1][2])[0] / 256.0
            rows.append((r["t"], b, f, dist))
            if out:
                out.write("t %.1f 322B %.3f 322F %d/256 kept %.4f slotdist %.1f\n" % (r["t"], b, f, b * f / 256.0,
                                                                                     dist))
        time.sleep(0.5)
    sc.stop_v86()
    bplog.delete(bp_id)
    sc.ex("RUN")
    if not rows:
        print("no hits")
        return 1
    per_f = collections.Counter(f for _, _, f, _ in rows)
    kept = sum(b * f / 256.0 for _, b, f, _ in rows) / len(rows)
    span = (rows[-1][0] - rows[0][0]) / 1000.0
    print("%d formation steps over %.1f s emulated" % (len(rows), span))
    print("322F spread: " + ", ".join("%d/256 x%d" % kv for kv in sorted(per_f.items())))
    print("mean 322B %.2f, mean kept (322B x 322F) %.4f" % (sum(b for _, b, _, _ in rows) / len(rows), kept))
    print("slot distance %.1f -> %.1f m (%.2f m/s)" % (rows[0][3], rows[-1][3],
                                                    (rows[-1][3] - rows[0][3]) / max(span, 1e-6)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
