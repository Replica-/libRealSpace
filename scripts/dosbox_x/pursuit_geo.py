"""GOG's pursuit tick geometry in the running original (MISN-12A, GAPS item 41): a logging breakpoint at the return
from 13fc:0803 in the pursuit tick (16e0:00ad) dumps the maneuver object (far [bp+6]: +0Ah own world object, +11h
the target) and the geometry globals 4E2D bearing, 4E2F heading difference, 4E31 aspect, 4E33 distance, the values
the six mark (16e0:00b7..0100) tests: team FFh, target = player (DS:5092), distance < 4E39, |4E2D| < 30, |4E2F| < 30.

    python -I pursuit_geo.py STATE SECONDS OUT.txt
"""
import os
import re
import struct
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import sc  # noqa: E402
import bplog  # noqa: E402
import objects  # noqa: E402
import states  # noqa: E402
import m2_watch  # noqa: E402


def main():
    state, secs, out_path = sys.argv[1], float(sys.argv[2]), sys.argv[3]
    states.load(state)
    time.sleep(1.0)
    load = sc.strike_load()
    sc.stop_v86()
    sc.ex("BPDEL *")
    bplog.open_log()
    bplog.add("%X:00AD" % (load + 0x06E0), "M=@SS:BP+6,14", "M=DS:4E2D,0A", "M=DS:5092,2", resume=False)
    sc.ex("RUN")
    time.sleep(secs)
    sc.stop_v86()
    sc.ex("BPDEL *")
    sc.ex("RUN")
    time.sleep(1)
    a, _ = objects.read_ds()
    rows, player = objects.objects(a, {0x25F6: "plane"})
    names = {p: ("PLAYER" if p == player else m2_watch.name(a, p)) for p, *_ in rows}
    out = open(out_path, "w")
    t0 = None
    for line in open(bplog.LOG):
        t = re.search(r" t=([\d.]+)", line)
        mems = re.findall(r"M\d=\S+?:\S+?:([0-9A-Fa-f]+)", line)
        if not t or len(mems) < 3:
            continue
        obj = bytes.fromhex(mems[0])
        geo = bytes.fromhex(mems[1])
        player_obj = struct.unpack("<H", bytes.fromhex(mems[2]))[0]
        own, target = struct.unpack_from("<H", obj, 0x0A)[0], struct.unpack_from("<H", obj, 0x11)[0]
        bearing, hdiff, aspect = struct.unpack_from("<hhh", geo, 0)
        dist = struct.unpack_from("<i", geo, 6)[0]
        tt = float(t.group(1))
        t0 = tt if t0 is None else t0
        mark = target == player_obj and dist < 1400 and abs(bearing) < 30 and abs(hdiff) < 30
        out.write("%8.2f %-10s -> %-10s d %6d bearing %4d hdiff %4d aspect %4d%s\n" % (
            (tt - t0) / (1000.0 if tt > 10000 else 1.0), names.get(own, "%04X" % own), names.get(target, "%04X" % target),
            dist, bearing, hdiff, aspect, "  MARK" if mark else ""))
    out.close()
    print("wrote", out_path)


if __name__ == "__main__":
    main()
