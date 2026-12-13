"""How fast the original's game time runs against real (emulated) time.

A logging breakpoint at 5c6a:2f91 (the return from the frame timer 5b34:050f) records, at each call, DS:322B/322F
and the player's position (object +12h) and velocity (flight block +8, block = object +51h), with DOSBox-X's emulated
time t (ms, what a real PC's clock would show). Calls where the player has not moved are not simulation steps (the
timer sits in a loop, 5c6a:2f8c..307a). Over the moving ones:

    game time   = sum of the step lengths (distance moved / speed), checked against the sum of 322F
    rate        = game time / emulated time       (1.0 = the game runs at real speed)

    python -I game_clock.py SECONDS OUT.txt       (the game must be flying)
"""
import math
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
    ds = load + 0x6C4C
    obj = struct.unpack("<H", sc.mem("%X:5092" % ds, 2))[0]
    blk = struct.unpack("<H", sc.mem("%X:%X" % (ds, obj + 0x51), 2))[0]
    bplog.open_log()
    rd = bplog.Reader(from_start=True)
    bp_id = bplog.add("%X:2F91" % (load + 0x4C6A), "M=%X:3228,10" % ds, "M=%X:%X,C" % (ds, obj + 0x12),
                      "M=%X:%X,C" % (ds, blk + 8), resume=True)
    rows = []
    t0 = time.time()
    while time.time() - t0 < secs:
        for r in rd.lines():
            m = r["mem"]
            if len(m) < 3 or None in m:
                continue
            b = struct.unpack_from("<i", m[0][2], 3)[0] / 256.0
            f = struct.unpack_from("<i", m[0][2], 7)[0]
            p = [v / 256.0 for v in struct.unpack_from("<iii", m[1][2], 0)]
            v = [x / 256.0 for x in struct.unpack_from("<iii", m[2][2], 0)]
            rows.append((r["t"], b, f, p, v))
        time.sleep(0.3)
    sc.stop_v86()
    bplog.delete(bp_id)
    sc.ex("RUN")
    if len(rows) < 2:
        print("no hits")
        return 1
    calls = steps = 0
    game_dist = game_322f = 0.0
    out = open(path, "w")
    for (t0_, b0, f0, p0, v0), (t1, b1, f1, p1, v1) in zip(rows, rows[1:]):
        calls += 1
        d = math.dist(p0, p1)
        speed = math.sqrt(sum(c * c for c in v0))
        out.write("t %.1f dt_emul %.1f ms 322B %.2f 322F %d moved %.3f speed %.2f step %.4f s\n" % (
            t1, t1 - t0_, b1, f1, d, speed, d / speed if speed > 1 else 0.0))
        if d > 0.01 and speed > 30.0:
            steps += 1
            game_dist += d / speed
            game_322f += f0 / 256.0
    out.close()
    emul = (rows[-1][0] - rows[0][0]) / 1000.0
    print("%d timer calls, %d of them moved the player, over %.1f s emulated" % (calls, steps, emul))
    print("game time from distance/speed: %.1f s -> rate %.3f" % (game_dist, game_dist / emul))
    print("game time from sum of 322F:    %.1f s -> rate %.3f" % (game_322f, game_322f / emul))
    print("drawn frames a second (moving calls / emulated s): %.2f" % (steps / emul))
    return 0


if __name__ == "__main__":
    sys.exit(main())
