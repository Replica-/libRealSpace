"""The original's force sum (GOG 5401:061b) for every aircraft, every frame, with logging breakpoints: at 5401:078C
(live load+4401h) the four summed vectors (locals [bp-14h] thrust 52e0:0af6, [bp-20h] aero 5401:0142, [bp-2Ch]
52e0:06b5, [bp-38h] drag 5401:03f8; body frame x right, y nose, z up; units of 256 N), their sum DS:56A8, and the
flight block (SI): +08h velocity (24.8 m/s, world), +16h the alpha command.

    python -I force_all.py STATE SECONDS OUT.txt

OUT has one line per hit: t (emulated ms), SI, speed, alpha command, A, B, C, D, sum (kN).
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
    states.load(state)
    time.sleep(1.0)
    load = sc.strike_load()
    sc.stop_v86()
    sc.ex("BPDEL *")
    bplog.open_log()
    bid = bplog.add("%X:0712" % (load + 0x4401), "M=DS:56A8,C", "M=SS:BP-38,38", "M=DS:SI,20", resume=False)
    qid = bplog.add("%X:0A22" % (load + 0x4401), "M=SS:BP-38,38", resume=False)
    aid = bplog.add("%X:0254" % (load + 0x4401), "M=SS:BP-26,26", resume=False)
    sc.ex("RUN")
    time.sleep(secs)
    sc.stop_v86()
    sc.ex("BPDEL *")
    sc.ex("RUN")
    out = open(out_path, "w")
    kn = 256.0 / 256.0 / 1000.0 * 256.0  # a 24.8 value of 256-N units: raw / 256 x 256 N = raw N; / 1000 -> kN

    last_q = {}
    last_a = {}
    for line in open(bplog.LOG):
        m_si = re.search(r"ESI=([0-9A-F]+)", line)
        t = re.search(r"\bt=([\d.]+)", line)
        mems = re.findall(r"M\d=\S+?:\S+?:([0-9A-Fa-f]+)", line)
        if not m_si or not mems:
            continue
        si = int(m_si.group(1), 16) & 0xFFFF
        if "id=%d " % qid in line:
            # the alpha command's locals: [bp-4] q, [bp-16h] the load demand
            ql = bytes.fromhex(mems[0])
            last_q[si] = (s32(struct.unpack_from("<I", ql, 0x38 - 0x4)[0]) / 256.0,
                          s32(struct.unpack_from("<I", ql, 0x38 - 0x16)[0]) / 256.0)
            continue
        if "id=%d " % aid in line:
            # 5401:0254, the aero force (alpha within the stall limit): [bp-4] alpha, [bp-18h] q / 256
            al = bytes.fromhex(mems[0])
            last_a[si] = s32(struct.unpack_from("<I", al, 0x26 - 0x4)[0]) / 256.0
            continue
        if "id=%d " % bid not in line or len(mems) < 3:
            continue
        loc = bytes.fromhex(mems[1])
        blk = bytes.fromhex(mems[2])

        def vec(off):  # [bp-off] in the dump that starts at bp-38h
            return [s32(v) for v in struct.unpack_from("<III", loc, 0x38 - off)]

        alpha = s32(struct.unpack_from("<I", blk, 0x16)[0]) / 256.0
        q, demand = last_q.get(si, (float("nan"), float("nan")))
        parts = []
        total = [0.0, 0.0, 0.0]
        for name, off in (("A", 0x14), ("B", 0x20), ("C", 0x2C), ("D", 0x38)):
            v = [c * kn / 256 for c in vec(off)]
            if name != "C":  # 5401:072b..0774 sums A, B and D
                total = [a + b for a, b in zip(total, v)]
            parts.append("%s %7.1f %7.1f %7.1f" % (name, v[0], v[1], v[2]))
        out.write("t %s %04X q %7.0f demand %4.1f cmd %6.2f alpha %6.2f | %s | sum %7.1f %7.1f %7.1f\n" % (
            t.group(1) if t else "?", si, q, demand, alpha, last_a.get(si, float("nan")), " | ".join(parts), total[0], total[1], total[2]))
    out.close()
    print("wrote", out_path)


if __name__ == "__main__":
    main()
