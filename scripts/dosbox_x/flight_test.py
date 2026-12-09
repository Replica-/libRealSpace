"""Fly a fixed input sequence in the running original and log the player's position against game time.

For comparing the flight model with the remake (doc/decomp/GAPS.md item 3): the same keys at the same game times,
then positions compared. Times are game seconds after the first flight frame (frame counter word_70466, one frame
= the frame step dword_70458, 0.0391 s in DOSBox-X). Start the mission first (start.py MISN-1A) and wait ~60 s.

    python -I flight_test.py OUT.tsv [SECONDS]

Each key line records the frame it was pressed and released, so the remake can be driven at the same frames.
"""
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402

STEPS = [  # (game seconds after flight start, scan code, hold real seconds, what)
    (2.0, 0x0B, 0.15, "throttle_full"),
    (20.0, 0x50, 1.0, "pull"),
    (25.0, 0x26, 0.15, "gear"),
]


def sample(load, delta):
    ds = load + 0x6C4C
    frame = sc.frame_counter(delta)
    step = struct.unpack("<i", sc.phys(0x70458 + delta, 4))[0] / 256.0
    ptr = struct.unpack("<H", sc.mem("%X:5092" % ds, 2))[0]
    obj = sc.mem("%X:%X" % (ds, ptr), 0x20)
    x, y, z = (v / 256.0 for v in struct.unpack_from("<iii", obj, 0x12))
    # player velocity, 24.8 m/s, x east / y north / z up: DS:CAA0 in MISN-1A (found by find_velocity.py; a heap
    # block, so check it reads 0 on the runway)
    vx, vy, vz = (v / 256.0 for v in struct.unpack("<iii", sc.mem("%X:CAA0" % ds, 12)))
    return frame, step, x, y, z, vx, vy, vz


def main():
    out = open(sys.argv[1], "w")
    secs = float(sys.argv[2]) if len(sys.argv) > 2 else 70.0
    out.write("frame\tt\tstep\tx\ty\tz\tspeed\tvx\tvy\tvz\tevent\n")
    load = delta = None
    f0 = None
    while f0 is None:
        try:
            sc.stop_v86()
            load = load or sc.strike_load()
            delta = delta if delta is not None else sc.data_delta()
            f = sc.frame_counter(delta)
            if f > 0:
                f0 = f
        except Exception:
            pass
        sc.ex("RUN")
        time.sleep(2)
    steps = list(STEPS)
    t = 0.0
    while t < secs:
        sc.stop_v86()
        frame, step, x, y, z, vx, vy, vz = sample(load, delta)
        t = (frame - f0) * step
        speed = (vx * vx + vy * vy + vz * vz) ** 0.5
        row = "%d\t%.2f\t%.4f\t%.1f\t%.1f\t%.1f\t%.1f\t%.1f\t%.1f\t%.1f\t" % (frame, t, step, x, y, z, speed, vx, vy,
                                                                          vz)
        out.write(row + "\n")
        out.flush()
        print(row, flush=True)
        sc.ex("RUN")
        while steps and t >= steps[0][0]:
            at, code, hold, what = steps.pop(0)
            sc.ex("OUTP 64 D2")
            sc.ex("OUTP 60 %02X" % code)
            sc.stop_v86()
            fa = sc.frame_counter(delta)
            sc.ex("RUN")
            time.sleep(hold)
            sc.stop_v86()
            fb = sc.frame_counter(delta)
            sc.ex("RUN")
            sc.ex("OUTP 64 D2")
            sc.ex("OUTP 60 %02X" % (code | 0x80))
            line = "%d\t%.2f\t\t\t\t\t\t\t\t\t%s press %d release %d" % (fa, (fa - f0) * step, what, fa - f0, fb - f0)
            out.write(line + "\n")
            print(line, flush=True)
        time.sleep(0.5)
    out.close()


if __name__ == "__main__":
    main()
