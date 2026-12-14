"""The MiGs' run-in before the first pass in the original (MISN-5B, GAPS item 23): fly the mission from its start with
m3c_watch.py's keys, arm a logging breakpoint at the force sum (5401:0712, as force_all.py) ARM seconds after the
flight starts (before the last autopilot press: the debugger must not be polled during the fly-by, a logging
breakpoint is not polled), keep it SECONDS, then name the flight blocks (world object +51h) and write per aircraft:
emulated time, thrust / aero lift / drag (kN, body y / z) and the alpha command (flight +16h).

    python -I runin_log.py ARM SECONDS OUT.txt        (after start.py MISN-5B; e.g. 80 40)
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
import m2_watch  # noqa: E402
import misn1a_combat as m  # noqa: E402
from m3c_watch import KEYS  # noqa: E402


def s32(x):
    return x - 2 ** 32 if x >= 2 ** 31 else x


def main():
    arm, secs, out_path = float(sys.argv[1]), float(sys.argv[2]), sys.argv[3]
    time.sleep(55)  # polling while the game loads breaks it
    while m.frame() < 1:
        time.sleep(5)
    t0 = time.time()
    pending = list(KEYS)
    armed = False
    while pending or not armed:
        time.sleep(0.2)
        while pending and time.time() - t0 >= pending[0][0]:
            at, code, hold, what = pending.pop(0)
            sc.key(code, hold)
            print("%6.1f s key %s" % (time.time() - t0, what), flush=True)
        if not armed and time.time() - t0 >= arm:
            sc.stop_v86()
            load = sc.strike_load()
            sc.ex("BPDEL *")
            bplog.open_log()
            bplog.add("%X:0712" % (load + 0x4401), "M=SS:BP-38,38", "M=DS:SI,20", resume=False)
            sc.ex("RUN")
            armed = True
            print("%6.1f s armed" % (time.time() - t0), flush=True)
    time.sleep(max(0.0, arm + secs - (time.time() - t0)))
    sc.stop_v86()
    sc.ex("BPDEL *")
    sc.ex("RUN")
    time.sleep(1)
    a, _ = objects.read_ds()
    rows, player = objects.objects(a, {0x25F6: "plane"})
    ds = objects._cache["load"] + 0x6C4C
    names = {}
    sc.stop_v86()
    for p, *_ in rows:
        o = sc.mem("%X:%X" % (ds, p), 0x60)
        # world object +51h points AFh past the flight block the force sum gets in SI
        names[struct.unpack_from("<H", o, 0x51)[0] - 0xAF] ="PLAYER" if p == player else m2_watch.name(a, p)
    sc.ex("RUN")
    out = open(out_path, "w")
    out.write("blocks: %s\n" % " ".join("%04X=%s" % kv for kv in sorted(names.items())))
    for line in open(bplog.LOG):
        m_si = re.search(r"ESI=([0-9A-F]+)", line)
        t = re.search(r" t=([\d.]+)", line)
        mems = re.findall(r"M\d=\S+?:\S+?:([0-9A-Fa-f]+)", line)
        if not m_si or len(mems) < 2:
            continue
        si = int(m_si.group(1), 16) & 0xFFFF
        loc, blk = bytes.fromhex(mems[0]), bytes.fromhex(mems[1])

        def vec(off):  # [bp-off], kN
            return [s32(v) / 1000.0 for v in struct.unpack_from("<III", loc, 0x38 - off)]

        # (DS:SI+08h is not the velocity here: it reads a constant; the speed shows in the drag at low lift,
        # about 9.6e-4 kN per unit of q for the MiG-21, the remake's Cd 0.96 polar)
        out.write("t %s %-10s | thrust %6.1f lift %6.1f drag %7.1f | alpha cmd %6.2f\n" % (
            t.group(1) if t else "?", names.get(si, "%04X" % si), vec(0x14)[1], vec(0x20)[2], vec(0x38)[1],
            s32(struct.unpack_from("<I", blk, 0x16)[0]) / 256.0))
    out.close()
    print("wrote", out_path)


if __name__ == "__main__":
    main()
