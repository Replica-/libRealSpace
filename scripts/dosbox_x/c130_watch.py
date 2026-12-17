"""MISN-1A in the original: does a MiG run into the C-130? Fly the mission from its start with m3c_watch.py's keys
(autopilot presses, the player otherwise flying straight), then every half second read the aircraft and log the
distance from each MiG to the C-130 and every aircraft that drops out of the list (killed).

    python -I c130_watch.py SECONDS OUT.txt        (after start.py MISN-1A)
"""
import math
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import sc  # noqa: E402
import objects  # noqa: E402
import m2_watch  # noqa: E402
import misn1a_combat as m  # noqa: E402
from m3c_watch import KEYS  # noqa: E402


def scan():
    a, _ = objects.read_ds()
    rows, player = objects.objects(a, {0x25F6: "plane"})
    out = {}
    for p, vt, kind, x, y, z in rows:
        who = "PLAYER" if p == player else m2_watch.name(a, p)
        out["%s@%04X" % (who, p)] = (x, y, z)
    return out


def main():
    secs, out_path = float(sys.argv[1]), sys.argv[2]
    time.sleep(55)  # polling while the game loads breaks it
    while m.frame() < 1:
        time.sleep(5)
    t0 = time.time()
    pending = list(KEYS)
    out = open(out_path, "w")
    seen = {}
    closest = {}
    while time.time() - t0 < secs:
        while pending and time.time() - t0 >= pending[0][0]:
            at, code, hold, what = pending.pop(0)
            sc.key(code, hold)
            out.write("%6.1f key %s\n" % (time.time() - t0, what))
        sc.stop_v86()
        planes = scan()
        sc.ex("RUN")
        t = time.time() - t0
        for k in planes:
            if k not in seen:
                out.write("%6.1f appears %s at (%.0f, %.0f, %.0f)\n" % ((t, k) + planes[k]))
            seen[k] = t
        for k in list(seen):
            if k not in planes and seen[k] is not None:
                out.write("%6.1f gone %s (last seen %.1f)\n" % (t, k, seen[k]))
                seen[k] = None
        # the C-130 carries no pilot name
        c130 = [v for k, v in planes.items() if k.startswith("?@")]
        if c130:
            cx, cy, cz = c130[0]
            parts = []
            for k, (x, y, z) in planes.items():
                if "MIG" in k:
                    d = math.sqrt((x - cx) ** 2 + (y - cy) ** 2 + (z - cz) ** 2)
                    closest[k] = min(closest.get(k, 1e9), d)
                    parts.append("%s %.0f" % (k.split("@")[0], d))
            out.write("%6.1f c130 h %.0f | %s\n" % (t, cz, ", ".join(parts)))
        out.flush()
        time.sleep(0.5)
    out.write("closest to the C-130: %s\n" % ", ".join("%s %.0f" % kv for kv in sorted(closest.items())))
    out.close()
    print("wrote", out_path)


if __name__ == "__main__":
    main()
