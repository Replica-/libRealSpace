"""MISN-1A in the original: with the player on a MiG's tail, does the MiG turn on the C-130 and run into it?
Fly the mission with m3c_watch.py's keys; ARM seconds after the flight starts take the MiG sent at the C-130 (pilot
+124h; else the nearest) and, for
HOLD seconds, put the player DIST m behind it along its track once a second (position only: a player chasing it).
Then log every half second for AFTER seconds that MiG's air target (pilot +1F2h), its distance to the C-130 and every
aircraft that drops out (killed). Compared with the remake's `behind MIG PLAYER DIST` (out/c130).

    python -I c130_pass.py ARM HOLD AFTER DIST OUT.txt     (after start.py MISN-1A; e.g. 105 15 60 500)
"""
import math
import os
import struct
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
    """{object pointer: (name, (x, y, z), air target)} for every aircraft, the player's pointer, DS segment."""
    a, _ = objects.read_ds()
    rows, player = objects.objects(a, {0x25F6: "plane"})
    out = {}
    for p, vt, kind, x, y, z in rows:
        off, seg = struct.unpack_from("<HH", a, p + 0x55)
        target = assigned = None
        if p != player and seg != 0:
            target = struct.unpack_from("<H", sc.mem("%X:%X" % (seg, off + 0x1F2), 2))[0]
            assigned = struct.unpack_from("<H", sc.mem("%X:%X" % (seg, off + 0x124), 2))[0]
        out[p] = ("PLAYER" if p == player else m2_watch.name(a, p), (x, y, z), target, assigned)
    return out, player, objects._cache["load"] + 0x6C4C


def dist(u, v):
    return math.sqrt(sum((a - b) ** 2 for a, b in zip(u, v)))


def main():
    arm, hold, after, back, out_path = (float(sys.argv[1]), float(sys.argv[2]), float(sys.argv[3]), float(sys.argv[4]),
                                        sys.argv[5])
    time.sleep(55)  # polling while the game loads breaks it
    while m.frame() < 1:
        time.sleep(5)
    t0 = time.time()
    pending = list(KEYS)
    out = open(out_path, "w")
    mig = c130 = None
    last = None
    seen = set()
    while time.time() - t0 < arm + hold + after:
        while pending and time.time() - t0 >= pending[0][0]:
            at, code, hold_s, what = pending.pop(0)
            sc.key(code, hold_s)
            out.write("%6.1f key %s\n" % (time.time() - t0, what))
        t = time.time() - t0
        if t < arm:
            time.sleep(0.5)
            continue
        sc.stop_v86()
        planes, player, ds = scan()
        for p in list(seen):
            if p not in planes:
                out.write("%6.1f gone %04X\n" % (t, p))
                seen.discard(p)
        seen |= set(planes)
        if mig is None:
            c130 = next((p for p, v in planes.items() if v[0] == "?"), None)
            migs = [p for p, v in planes.items() if v[0].startswith("MIG")]
            if c130 is not None and migs:
                # the MiG the mission sends at the C-130 (pilot +124h, order A7): wait for one (the hold starts then)
                out.write("%6.1f assigned targets: %s\n" % (t, ", ".join(
                    "%s %04X" % (planes[p][0], planes[p][3] or 0) for p in migs)))
                sent = [p for p in migs if planes[p][3] == c130]
                if sent:
                    mig = sent[0]
                    arm = t
                    out.write("%6.1f MiG %s %04X assigned the C-130 %04X, %.0f m\n" % (
                        t, planes[mig][0], mig, c130, dist(planes[mig][1], planes[c130][1])))
        if mig in planes and c130 in planes:
            name, pos, target, _ = planes[mig]
            if last is not None and t - arm < hold:
                vx, vy, vz = (a - b for a, b in zip(pos, last[1]))
                n = math.sqrt(vx * vx + vy * vy + vz * vz)
                if n > 1:
                    x, y, z = (pos[0] - vx / n * back, pos[1] - vy / n * back, pos[2] - vz / n * back)
                    b = struct.pack("<iii", int(x * 256), int(y * 256), int(z * 256))
                    sc.ex("SM %X:%X %s" % (ds, player + 0x12, " ".join("%02X" % c for c in b)))
            tname = planes[target][0] if target in planes else ("%04X" % target if target is not None else "-")
            out.write("%6.1f %s target %s, to C-130 %.0f, to player %.0f%s\n" % (
                t, name, tname, dist(pos, planes[c130][1]), dist(pos, planes[player][1]),
                "  (holding the player behind)" if t - arm < hold else ""))
            last = (t, pos)
        elif mig is not None:
            out.write("%6.1f MiG %04X or C-130 %04X gone\n" % (t, mig, c130 or 0))
        sc.ex("RUN")
        out.flush()
        time.sleep(1.0 if t - arm < hold else 0.5)
    out.close()
    print("wrote", out_path)


if __name__ == "__main__":
    main()
