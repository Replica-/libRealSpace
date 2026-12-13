"""The original's attitude servo (GOG 52e0:0bb0, listing sub_4791E "Aero_ComputeForcesMain") for every aircraft, with
logging breakpoints so the game runs on. The debugger's logging breakpoints only fire at the start of a code block,
which a call's return always is: so at 52e0:0D5B / 0D19 (live load+42e0h), the returns of the pitch term's square
root for a positive / negative alpha error:
    [bp-4] q' = q x stability / 100, [bp-0Ah] alpha (body), [bp-18h] alpha error (+16h command - alpha),
    [bp-54h] / [bp-40h] sqrt(q' |err|): the target pitch rate is twice it (before the err x fps clamp),
and the flight block (SI): +04h the pitch rate, +16h the alpha command. All deg, deg/s, deg/s^2.

    python -I servo_all.py STATE SECONDS OUT.txt [SI OBJECT]

With SI and its OBJECT (hex), only that aircraft is logged, with the object's orientation rows (+2Ch, span / nose /
up, 24.8) and position (+12h): the nose's turn rate per frame ("nose") against the flight path's ("path").
"""
import math
import os
import re
import struct
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import sc  # noqa: E402
import bplog  # noqa: E402
import states  # noqa: E402


def s32(x):
    return x - 2 ** 32 if x >= 2 ** 31 else x


def main():
    state, secs, out_path = sys.argv[1], float(sys.argv[2]), sys.argv[3]
    only = int(sys.argv[4], 16) if len(sys.argv) > 4 else None
    obj = int(sys.argv[5], 16) if len(sys.argv) > 5 else None
    states.load(state)
    time.sleep(1.0)
    load = sc.strike_load()
    sc.stop_v86()
    sc.ex("BPDEL *")
    bplog.open_log()
    spec = ["M=SS:BP-B8,B8", "M=DS:SI,20"]
    if obj is not None:
        spec = ["IF=SI,%X" % only] + spec + ["M=DS:%X,24" % (obj + 0x2C), "M=DS:%X,C" % (obj + 0x12)]
    bid = bplog.add("%X:0D5B" % (load + 0x42E0), *spec, resume=False)
    nid = bplog.add("%X:0D19" % (load + 0x42E0), *spec, resume=False)
    sc.ex("RUN")
    time.sleep(secs)
    sc.stop_v86()
    sc.ex("BPDEL *")
    sc.ex("RUN")
    out = open(out_path, "w")
    prev = None
    for line in open(bplog.LOG):
        neg = "id=%d " % nid in line
        if "id=%d " % bid not in line and not neg:
            continue
        m_si = re.search(r"ESI=([0-9A-F]+)", line)
        t = re.search(r"\bt=([\d.]+)", line)
        mems = re.findall(r"M\d=\S+?:\S+?:([0-9A-Fa-f]+)", line)
        if not m_si or len(mems) < 2:
            continue
        si = int(m_si.group(1), 16) & 0xFFFF
        if only is not None and si != only:
            continue
        loc = bytes.fromhex(mems[0])
        blk = bytes.fromhex(mems[1])

        def local(off):  # [bp-off] in the dump that starts at bp-0B8h
            return s32(struct.unpack_from("<I", loc, 0xB8 - off)[0]) / 256.0

        rate = s32(struct.unpack_from("<I", blk, 0x04)[0]) / 256.0
        cmd = s32(struct.unpack_from("<I", blk, 0x16)[0]) / 256.0
        extra = ""
        if obj is not None and len(mems) >= 4 and t:
            rows = [v / 256.0 for v in struct.unpack("<9i", bytes.fromhex(mems[2]))]
            nose = rows[3:6]
            pos = [v / 256.0 for v in struct.unpack("<3i", bytes.fromhex(mems[3]))]
            now = float(t.group(1)) / 1000.0
            if prev is not None and now > prev[0]:
                def ang(a, b):
                    na = math.sqrt(sum(x * x for x in a))
                    nb = math.sqrt(sum(x * x for x in b))
                    if na < 1e-9 or nb < 1e-9:
                        return float("nan")
                    c = sum(x * y for x, y in zip(a, b)) / na / nb
                    return math.degrees(math.acos(max(-1.0, min(1.0, c))))
                step = [b - a for a, b in zip(prev[2], pos)]
                path = ang(prev[3], step) / (now - prev[0]) if prev[3] is not None else float("nan")
                extra = " | nose %6.2f deg/s path %6.2f deg/s dt %.3f" % (ang(prev[1], nose) / (now - prev[0]), path,
                                                                           now - prev[0])
                prev = (now, nose, pos, step)
            else:
                prev = (now, nose, pos, None)
        target = -2 * local(0x40) if neg else 2 * local(0x54)
        out.write("t %s %04X qs %6.1f alpha %6.2f cmd %6.2f err %6.2f target %7.2f rate %7.2f%s\n" % (
            t.group(1) if t else "?", si, local(0x4), local(0xA), cmd, local(0x18), target, rate, extra))
    out.close()
    print("wrote", out_path)


if __name__ == "__main__":
    main()
