"""MISN-3C comparison run in the original (start it with start.py MISN-3C first).

Flies the take-off and four autopilots (keys at 4, 18, 23, 40, 55, 70, 85 s real time, as the remake's autotest
m3c.txt does at 4, 18, 23, 40, 55, 70, 85 s), waits 7 s off the debugger, then samples every plane each PERIOD s:
position, distance to the player, and for the AI planes the running maneuver, leader, air target and follow fields
(the same reads as m3_watch.py). Every plane is kept, whatever its name.

MISN-3C's MiG-29s come when flag 3 >= 4 (program 8, run while the player is in area 3), as destroying the
stockpile's targets would do. With FLAG VALUE NEAR, mission flag FLAG is set to VALUE once the player is within NEAR
m of the stockpile (area 3, at -50000, 30000 in the remake's x, z); the remake's autotest does `setflag 3,4`.

    python -I m3c_watch.py SECONDS PERIOD OUT.txt [FLAG VALUE NEAR]

It works for any mission with these keys (MISN-4A: out/m4a). M3C_EARLY=1 samples from the first autopilot on;
M3C_NOW=1 samples at once with no keys (after states.py load). M3C_RESCAN=S looks for new planes every S seconds
(default 20).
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

RESCAN = float(os.environ.get("M3C_RESCAN", "20"))  # seconds between object scans
TARGET = (-50000.0, 30000.0)
KEYS = m.STEPS[:4] + [(55, 0x1E, 0.15, "A: autopilot"), (70, 0x1E, 0.15, "A: autopilot"),
                      (85, 0x1E, 0.15, "A: autopilot")]


def scan():
    a, frame = objects.read_ds()
    rows, player = objects.objects(a, {0x25F6: "plane"})
    return {p: ("PLAYER" if p == player else m2_watch.name(a, p)) for p, *_ in rows}, player


def flags_ptr(ds):
    blk = struct.unpack("<H", sc.mem("%X:36F2" % ds, 2))[0]  # see m2_flags.py
    n = struct.unpack("<H", sc.mem("%X:%X" % (ds, blk + 0x48), 2))[0]
    off, seg = struct.unpack("<HH", sc.mem("%X:%X" % (ds, blk + 0x4A), 4))
    return seg, off, n


def main():
    secs, period = float(sys.argv[1]), float(sys.argv[2])
    out = open(sys.argv[3], "w")
    flag = (int(sys.argv[4]), int(sys.argv[5]), float(sys.argv[6])) if len(sys.argv) > 6 else None

    def emit(s):
        print(s, flush=True)
        out.write(s + "\n")
        out.flush()

    # M3C_NOW=1: sample at once, no keys (after states.py load)
    now = os.environ.get("M3C_NOW") == "1"
    if not now:
        time.sleep(55)  # polling while the game loads breaks it
        while m.frame() < 1:
            time.sleep(5)
    t0 = time.time()
    emit("flight started")
    # M3C_EARLY=1: sample from the first autopilot on, pressing the later keys between samples (to see each jump)
    early = os.environ.get("M3C_EARLY") == "1"
    pending = [] if now else list(KEYS)

    def press_due():
        while pending and time.time() - t0 >= pending[0][0]:
            at, code, hold, what = pending.pop(0)
            sc.key(code, hold)
            emit("%6.1f s key %s" % (time.time() - t0, what))

    while pending and (not early or pending[0][0] < 40):
        time.sleep(0.2)
        press_due()
    if not early and not now:
        time.sleep(7)
    planes, player, last_scan = {}, None, -1e9
    last_frame, game_s = None, 0.0
    t1 = time.time()
    while time.time() - t1 < secs:
        press_due()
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
        try:
            f = sc.frame_counter(objects._cache["delta"])
            dt = struct.unpack("<i", sc.phys(objects._cache["delta"] + 0x70458, 4))[0] / 256.0
            if last_frame is not None and f > last_frame:
                game_s += (f - last_frame) * dt
            last_frame = f
            fseg, foff, fn = flags_ptr(ds)
            fl = struct.unpack("<%dh" % min(fn, 8), sc.mem("%X:%X" % (fseg, foff), 2 * min(fn, 8))) if 0 < fn < 256 else ()
            rows = []
            for p, n in sorted(planes.items()):
                o = sc.mem("%X:%X" % (ds, p), 0x60)
                vt = struct.unpack_from("<H", o, 0)[0]
                x, y, z = (v / 256.0 for v in struct.unpack_from("<iii", o, 0x12))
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
                    mv += " lead %04X air %04X" % (struct.unpack_from("<H", pil, 0x132)[0],
                                                   struct.unpack_from("<H", pil, 0x1F2)[0])
                    mv += " form %d st %d sub %d react %d" % (pil[0x162], pil[0x136], pil[0x14D], pil[0x1EA])
                rows.append((p, n, vt, x, y, z, mv))
            pp = [r for r in rows if r[0] == player]
            px, py, pz = pp[0][3:6] if pp else (0, 0, 0)
            if flag and fn > flag[0] and math.hypot(px - TARGET[0], -py - TARGET[1]) < flag[2]:
                v = flag[1]
                sc.ex("SM %X:%X %02X %02X" % (fseg, foff + 2 * flag[0], v & 255, (v >> 8) & 255))
                emit("--- flag %d = %d set" % (flag[0], v))
                flag = None
        finally:
            sc.ex("RUN")
        emit("%6.1f s frame %d dt %.4f game %.1f s flags %s" % (time.time() - t1, f, dt, game_s,
                                                                " ".join(str(v) for v in fl)))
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
