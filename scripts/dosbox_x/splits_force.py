"""GAPS 71 in the original: start a MiG-21's split-S at a chosen height and log it to the ground or the pull-out.

MISN-1A with m3c_watch.py's keys; at ARM seconds the first MiG with an air target is put at (X, Y) raw, absolute height Z, with the
player's attitude (object +2Ch rows, the player on autopilot, so about level) turned YAW deg about the world up axis
and a velocity of SPEED m/s along its nose; the player and the other aircraft are sent 30 km away. Then its split-S
is started as 167c:1086 does: the type-6 entry of the pilot's list (+1B6 count, +1B8 entries of far object +
weight byte) becomes pilot +0Dh, with nothing saved (+2 = 0, as after a pursuit that ended), state +11h = 0 and
timer +12h = 8.0 (24.8, counted down by DS:322F). Every sample (about 0.2 s): the running maneuver and its state,
nose pitch and bank (rows), height, vertical speed and speed, until the MiG is gone or AFTER s have passed.

    python -I splits_force.py ARM AFTER OUT.txt X Y Z YAW SPEED      (after start.py MISN-1A)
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
import maneuver_watch  # noqa: E402
import misn1a_combat as m  # noqa: E402
from m3c_watch import KEYS  # noqa: E402


def sm(addr, data):
    sc.ex("SM %s %s" % (addr, " ".join("%02X" % c for c in data)))


def main():
    arm, after, out_path = float(sys.argv[1]), float(sys.argv[2]), sys.argv[3]
    x0, y0, z0, yaw, speed = (float(v) for v in sys.argv[4:9])
    time.sleep(55)  # polling while the game loads breaks it
    while m.frame() < 1:
        time.sleep(5)
    t0 = time.time()
    pending = list(KEYS)
    out = open(out_path, "w")
    while time.time() - t0 < arm:
        t = time.time() - t0
        while pending and t >= pending[0][0]:
            at, code, hold, what = pending.pop(0)
            sc.key(code, hold)
            out.write("%6.1f key %s\n" % (t, what))
        time.sleep(0.5)

    sc.stop_v86()
    a, _ = objects.read_ds()
    rows, player = objects.objects(a, {0x25F6: "plane"})
    ds = objects._cache["load"] + 0x6C4C
    names = {p: ("PLAYER" if p == player else m2_watch.name(a, p)) for p, *_ in rows}
    migs = [p for p in names if names[p].startswith("MIG")]
    if not migs:
        out.write("no MiG\n")
        sc.ex("RUN")
        return
    def engaged(p):  # a MiG already fighting: its pilot (+55h) has an air target (+1F2)
        poff_, pseg_ = struct.unpack_from("<HH", a, p + 0x55)
        return pseg_ and struct.unpack_from("<H", sc.mem("%X:%X" % (pseg_, poff_ + 0x1F2), 2), 0)[0] != 0
    fighting = [p for p in migs if engaged(p)]
    mig = (fighting or migs)[0]
    out.write("MiGs %s, fighting %s\n" % (" ".join("%04X" % p for p in migs), " ".join("%04X" % p for p in fighting)))
    # attitude: the player's rows turned YAW about up (GOG east-north-up)
    cy, sy = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    r = list(struct.unpack("<9i", sc.mem("%X:%X" % (ds, player + 0x2C), 36)))
    for k in range(3):
        ex, ny = r[3 * k], r[3 * k + 1]
        r[3 * k], r[3 * k + 1] = int(round(cy * ex - sy * ny)), int(round(sy * ex + cy * ny))
    sm("%X:%X" % (ds, mig + 0x2C), struct.pack("<9i", *r))
    nose = r[3:6]
    nn = math.sqrt(sum(float(c) * c for c in nose))
    blk = struct.unpack("<H", sc.mem("%X:%X" % (ds, mig + 0x51), 2))[0]
    sm("%X:%X" % (ds, blk + 8), struct.pack("<iii", *(int(c / nn * speed * 256) for c in nose)))
    sm("%X:%X" % (ds, mig + 0x12), struct.pack("<iii", int(x0 * 256), int(y0 * 256), int(z0 * 256)))
    for k, p in enumerate(names):
        if p != mig:
            sm("%X:%X" % (ds, p + 0x12), struct.pack("<iii", int((x0 + 30000 + 3000 * k) * 256), int(y0 * 256),
                                                     int((z0 + 1000) * 256)))
    poff, pseg = struct.unpack("<HH", sc.mem("%X:%X" % (ds, mig + 0x55), 4))
    pil = "%X:%X" % (pseg, poff)
    # the maneuver objects' segments are not always mapped where the CPU stopped (reads then return other memory):
    # stop again until the list's split-S entry reads as one (type 6, vtable 024C)
    obj = None
    for attempt in range(40):
        pb = sc.mem(pil, 0x200)
        n = struct.unpack_from("<H", pb, 0x1B6)[0]
        seen = []
        for k in range(n):
            eoff, eseg, w = struct.unpack_from("<HHb", pb, 0x1B8 + 5 * k)
            if eseg or eoff:
                o = sc.mem("%X:%X" % (eseg, eoff), 0x16)
                vt = struct.unpack_from("<H", o, 0)[0]
                seen.append("list %d: %04X:%04X type %02X vt %04X weight %d" % (k, eseg, eoff, o[0xC], vt, w))
                if o[0xC] == 6 and vt == 0x024C:
                    obj = (eseg, eoff)
        if obj is not None:
            out.write("attempt %d\n%s\n" % (attempt, "\n".join(seen)))
            break
        sc.ex("RUN")
        time.sleep(0.05)
        sc.stop_v86()
    if obj is None:
        out.write("no split-S in the list\n")
        sc.ex("RUN")
        return
    oseg, ooff = obj
    sm("%X:%X" % (oseg, ooff + 2), struct.pack("<HH", 0, 0))
    sm("%X:%X" % (oseg, ooff + 0x11), b"\x00" + struct.pack("<i", 0x800))
    sm("%X:%X" % (pseg, poff + 0x0D), struct.pack("<HH", ooff, oseg))
    sm("%X:%X" % (pseg, poff + 0x19), b"\x07")
    chk = sc.mem("%X:%X" % (oseg, ooff), 0x16)
    out.write("written: vt %04X type %02X state %d timer %.2f\n" % (struct.unpack_from("<H", chk, 0)[0], chk[0xC],
                                                                  chk[0x11], struct.unpack_from("<i", chk, 0x12)[0] / 256))
    out.write("MiG %s %04X at (%.0f, %.0f, %.0f) yaw %.0f speed %.0f: split-S %04X:%04X started\n" % (
        names[mig], mig, x0, y0, z0, yaw, speed, oseg, ooff))
    sc.ex("RUN")
    t1 = time.time()
    last_z = None
    while time.time() - t1 < after:
        t = time.time() - t1
        sc.stop_v86()
        o = sc.mem("%X:%X" % (ds, mig), 0x60)
        if struct.unpack_from("<H", o, 0)[0] != 0x25F6:
            out.write("%6.2f MiG gone (vtable %04X)\n" % (t, struct.unpack_from("<H", o, 0)[0]))
            sc.ex("RUN")
            break
        rr = struct.unpack_from("<9i", o, 0x2C)
        span, nose, up = rr[0:3], rr[3:6], rr[6:9]
        x, y, z = (v / 256.0 for v in struct.unpack_from("<iii", o, 0x12))
        vel = [v / 256.0 for v in struct.unpack_from("<iii", sc.mem("%X:%X" % (ds, blk + 8), 12))]
        pb = sc.mem(pil, 0x20)
        moff, mseg = struct.unpack_from("<HH", pb, 0x0D)
        mv, state, timer = "none", -1, 0.0
        if mseg or moff:
            mo = sc.mem("%X:%X" % (mseg, moff), 0x16)
            mv = maneuver_watch.VTABLES.get(struct.unpack_from("<H", mo, 0)[0], "type %02X" % mo[0xC])
            state, timer = mo[0x11], struct.unpack_from("<i", mo, 0x12)[0] / 256.0
        sc.ex("RUN")
        pitch = math.degrees(math.asin(max(-1.0, min(1.0, nose[2] / 256.0))))
        bank = math.degrees(math.atan2(span[2], up[2]))
        out.write("%6.2f %-18s st %2d timer %5.2f last %02X  pitch %6.1f bank %6.1f  z %7.1f vz %6.1f speed %5.1f  x %.0f y %.0f\n"
                  % (t, mv, state, timer, pb[0x19], pitch, bank, z, vel[2], math.sqrt(sum(v * v for v in vel)), x, y))
        out.flush()
        time.sleep(0.15)
    out.close()
    print("wrote", out_path)


if __name__ == "__main__":
    main()
