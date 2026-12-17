"""The original's terrain height under its aircraft, from the AI's own scratch: 13fc:018e..020a copies the pilot's
position into DS:4E95/4E99/4E9D (24.8, x y z) and leaves its height above ground (z - the terrain test 422c:038d) in
DS:4E91. Each stop of the emulator gives the last thinker's (x, y, ground = z - height). MISN-1A with m3c_watch.py's
keys; from ARM seconds, N stops a PERIOD apart.

    python -I ground_samples.py ARM N PERIOD OUT.txt      (after start.py MISN-1A)
"""
import os
import struct
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import sc  # noqa: E402
import objects  # noqa: E402
import misn1a_combat as m  # noqa: E402
from m3c_watch import KEYS  # noqa: E402


def main():
    arm, n, period, out_path = float(sys.argv[1]), int(sys.argv[2]), float(sys.argv[3]), sys.argv[4]
    time.sleep(55)
    while m.frame() < 1:
        time.sleep(5)
    t0 = time.time()
    pending = list(KEYS)
    out = open(out_path, "w")
    seen = set()
    while time.time() - t0 < arm:
        t = time.time() - t0
        while pending and t >= pending[0][0]:
            at, code, hold, what = pending.pop(0)
            sc.key(code, hold)
        time.sleep(0.5)
    sc.stop_v86()
    objects.read_ds()
    ds = objects._cache["load"] + 0x6C4C
    sc.ex("RUN")
    for k in range(n):
        time.sleep(period)
        sc.stop_v86()
        b = sc.mem("%X:4E91" % ds, 0x10)
        sc.ex("RUN")
        h = struct.unpack_from("<i", b, 0)[0]
        x, y, z = (v / 256.0 for v in struct.unpack_from("<iii", b, 4))
        key = (round(x), round(y))
        if key in seen:
            continue
        seen.add(key)
        out.write("x %.0f y %.0f z %.0f height %d ground %.0f\n" % (x, y, z, h, z - h))
        out.flush()
    out.close()
    print("wrote", out_path)


if __name__ == "__main__":
    main()
