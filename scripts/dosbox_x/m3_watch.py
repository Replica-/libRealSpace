"""MISN-3A comparison run in the original (start it with start.py MISN-3A first): flies m2_watch's keys up to the
first autopilot (which puts the player in the patrol area with the two MiG-29s), waits 7 s off the debugger (see
doc/decomp/DOSBOX_X_DEBUGGER_CRASH.md), then every PERIOD s reads the player, the other F-16 (Gwen) and every
MiG (name prefix MIG): position, distance to the player, and for the AI planes the running maneuver (pilot +55h far
-> +0Dh far -> vtable, maneuver_watch.VTABLES) and the air target (+1F2h).

    python -I m3_watch.py SECONDS PERIOD [OUT.txt]

The object list is read in full (heavy, 64 KB) only at the start and every RESCAN s; between those, each sample reads
60h bytes per plane and 200h per pilot. A plane whose vtable is no longer 25F6 is reported gone.
"""
import math
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402
import misn1a_combat as m  # noqa: E402
import m2_watch  # noqa: E402
import maneuver_watch  # noqa: E402
import objects  # noqa: E402

RESCAN = 20.0


def scan():
    a, frame = objects.read_ds()
    rows, player = objects.objects(a, {0x25F6: "plane"})
    planes = {}
    for p, *_ in rows:
        n = m2_watch.name(a, p)
        if p == player or n.startswith(("F-16", "MIG")):
            planes[p] = "PLAYER" if p == player else n
    return planes, player


def main():
    secs, period = float(sys.argv[1]), float(sys.argv[2])
    out = open(sys.argv[3], "w") if len(sys.argv) > 3 else None

    def emit(s):
        print(s, flush=True)
        if out:
            out.write(s + "\n")
            out.flush()

    time.sleep(55)  # polling while the game loads breaks it
    while m.frame() < 1:
        time.sleep(5)
    t0 = time.time()
    emit("flight started")
    for at, code, hold, what in m2_watch.STEPS[:4]:
        while time.time() - t0 < at:
            time.sleep(0.2)
        sc.key(code, hold)
        emit("%6.1f s key %s" % (time.time() - t0, what))
    time.sleep(7)
    planes, player, last_scan = {}, None, -1e9
    last_frame, game_s = None, 0.0  # game seconds since the first sample (frames x frame step)
    t1 = time.time()
    while time.time() - t1 < secs:
        if time.time() - last_scan > RESCAN:
            try:
                planes, player = scan()
                last_scan = time.time()
                emit("scan: " + " ".join("%04X=%s" % kv for kv in sorted(planes.items())))
            except Exception as e:
                emit("scan failed: %s" % e)
                time.sleep(1)
                continue
        ds = objects._cache["load"] + 0x6C4C
        sc.stop_v86()
        f = sc.frame_counter(objects._cache["delta"])
        dt = struct.unpack("<i", sc.phys(objects._cache["delta"] + 0x70458, 4))[0] / 256.0
        if last_frame is not None and f > last_frame:
            game_s += (f - last_frame) * dt
        last_frame = f
        rows = []
        for p, n in sorted(planes.items()):
            o = sc.mem("%X:%X" % (ds, p), 0x60)
            vt = struct.unpack_from("<H", o, 0)[0]
            x, y, z = (v / 256.0 for v in struct.unpack_from("<iii", o, 0x12))
            # the velocity the formation step reads from a leader (1911:1863: object +51h -> +8, int32 24.8 x3)
            blk = struct.unpack_from("<H", o, 0x51)[0]
            vel = struct.unpack_from("<iii", sc.mem("%X:%X" % (ds, blk), 0x14), 8) if blk else (0, 0, 0)
            mv = "vel %.1f " % (math.sqrt(sum((v / 256.0) ** 2 for v in vel)))
            poff, pseg = struct.unpack_from("<HH", o, 0x55)
            if p != player and pseg and vt == 0x25F6:
                pil = sc.mem("%X:%X" % (pseg, poff), 0x200)
                moff, mseg = struct.unpack_from("<HH", pil, 0x0D)
                if mseg or moff:
                    mvt = struct.unpack("<H", sc.mem("%X:%X" % (mseg, moff), 2))[0]
                    mv += maneuver_watch.VTABLES.get(mvt, "vt %04X" % mvt)
                else:
                    mv += "none"
                mv += " lead %04X" % struct.unpack_from("<H", pil, 0x132)[0]
                mv += " air %04X" % struct.unpack_from("<H", pil, 0x1F2)[0]
                # formation flag (+162h, 1911:21e3), follow state (+136h), engaged sub-state (+14Dh), reaction (+1EAh)
                mv += " form %d st %d sub %d react %d" % (pil[0x162], pil[0x136], pil[0x14D], pil[0x1EA])
            rows.append((p, n, vt, x, y, z, mv))
        sc.ex("RUN")
        pp = [r for r in rows if r[0] == player]
        px, py, pz = pp[0][3:6] if pp else (0, 0, 0)
        emit("%6.1f s frame %d dt %.4f game %.1f s" % (time.time() - t1, f, dt, game_s))
        for p, n, vt, x, y, z, mv in rows:
            if vt != 0x25F6:
                emit("   %04X %-10s gone (vt %04X)" % (p, n, vt))
                continue
            d = math.sqrt((x - px) ** 2 + (y - py) ** 2 + (z - pz) ** 2)
            emit("   %04X %-10s (%8.0f, %6.0f, %8.0f) d %6.0f %s" % (p, n, x, z, -y, d, mv))
        planes = {p: n for p, n in planes.items() if [r for r in rows if r[0] == p][0][2] == 0x25F6}
        time.sleep(period)


if __name__ == "__main__":
    main()
