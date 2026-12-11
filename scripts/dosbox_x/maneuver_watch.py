"""Which maneuver an AI aircraft of the running original flies (GOG_AI_BEHAVIOURS.md, 1521:0d8a): flies MISN-2A to
the Learjet (m2_watch's keys up to the first autopilot, then 7 s off the debugger for the fly-by, see
DOSBOX_X_DEBUGGER_CRASH.md), finds the plane, then every PERIOD s reads its pilot (object +55h, far) and prints the
running maneuver (pilot +0Dh, far; 0 = none) with its vtable and type, the last ended maneuver type (+19h), the
air target (+1F2h), the reaction state (+1EAh), the order (+10Ah) and its target (+132h), the goal
list bytes (+166h), the maneuver list (+1B6h count, +1B8h far) and the aircraft's position.

    python -I maneuver_watch.py NAME SECONDS PERIOD [OUT] [--now]      ("" picks the unnamed plane: the Learjet; else a name prefix, e.g. MIG2)
"""
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402
import misn1a_combat as m  # noqa: E402
import m2_watch  # noqa: E402
import objects  # noqa: E402

VTABLES = {  # maneuver object vtable (DS) -> type, what (GOG_AI_BEHAVIOURS.md section 1)
    0x02CC: "15h navigate", 0x02AC: "14h fly direction", 0x029C: "13h ground attack", 0x028C: "16h attack",
    0x027C: "0Eh climb-out", 0x026C: "0Fh slow recovery", 0x025C: "07h pursuit", 0x022C: "03h jink",
    0x023C: "04h zoom climb", 0x021C: "05h Immelmann", 0x024C: "06h split-S",
}


def main():
    now = "--now" in sys.argv
    argv = [a for a in sys.argv if a != "--now"]
    want, secs, period = argv[1], float(argv[2]), float(argv[3])
    out = open(argv[4], "w") if len(argv) > 4 else None

    def emit(s):
        print(s, flush=True)
        if out:
            out.write(s + "\n")
            out.flush()

    if not now:
        time.sleep(55)
        while m.frame() < 1:
            time.sleep(5)
        t0 = time.time()
        for at, code, hold, what in m2_watch.STEPS[:4]:
            while time.time() - t0 < at:
                time.sleep(0.2)
            sc.key(code, hold)
            emit("%6.1f s key %s" % (time.time() - t0, what))
        time.sleep(7)
    target = None
    t0 = time.time()
    while target is None and time.time() - t0 < 120:
        a, frame = objects.read_ds()
        rows, player = objects.objects(a, {0x25F6: "plane"})
        for p, *_ in rows:
            q = struct.unpack_from("<H", a, p + 0x1E)[0]
            name = a[q:q + 12].split(b"\0")[0].decode("latin-1") if q else ""
            if p != player and (name == want if not want else name.startswith(want)):  # names end in their DS address
                target = p
        if target is None:
            time.sleep(0.3)
    emit("tracking DS:%04X, first seen in frame %d" % (target, frame))
    ds = objects._cache["load"] + 0x6C4C
    delta = objects._cache["delta"]
    t1 = time.time()
    while time.time() - t1 < secs:
        sc.stop_v86()
        f = sc.frame_counter(delta)
        o = sc.mem("%X:%X" % (ds, target), 0x60)
        vt = struct.unpack_from("<H", o, 0)[0]
        x, y, z = (v / 256.0 for v in struct.unpack_from("<iii", o, 0x12))
        poff, pseg = struct.unpack_from("<HH", o, 0x55)
        pil = sc.mem("%X:%X" % (pseg, poff), 0x200) if pseg else b""
        mv = ""
        if pil:
            moff, mseg = struct.unpack_from("<HH", pil, 0x0D)
            if mseg or moff:
                mvt = struct.unpack("<H", sc.mem("%X:%X" % (mseg, moff), 2))[0]
                mv = "%04X:%04X vt %04X %s" % (mseg, moff, mvt, VTABLES.get(mvt, "?"))
            else:
                mv = "none"
            last = pil[0x19]
            air = struct.unpack_from("<H", pil, 0x1F2)[0]
            react = pil[0x1EA]
            order, order_target = struct.unpack_from("<H", pil, 0x10A)[0], struct.unpack_from("<H", pil, 0x132)[0]
            mv += " | last %02X air %04X react %d order %04X target %04X goals %s" % (
                last, air, react, order, order_target, pil[0x166:0x166 + 0x28].hex())
            mv += " mvrs +1B6 %s" % pil[0x1B6:0x1BC].hex()
            loff, lseg = struct.unpack_from("<HH", pil, 0x1B8)
            n = struct.unpack_from("<H", pil, 0x1B6)[0]
            if lseg and 0 < n < 20:
                mv += " list %s" % sc.mem("%X:%X" % (lseg, loff), 8 * n).hex()
        sc.ex("RUN")
        emit("frame %d vt %04X pos (%.0f, %.0f, %.0f) pilot %04X:%04X maneuver %s" % (
            f, vt, x, z, -y, pseg, poff, mv))
        if vt != 0x25F6:
            break
        time.sleep(period)


if __name__ == "__main__":
    main()
