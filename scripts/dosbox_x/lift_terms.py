"""The original's lift factors (GOG 5401:0142, GAPS item 46): a logging breakpoint at 5401:02e8 (return from the normalise in the lift path), after the alpha has
been clipped to the stall limit, dumps the locals [bp-4] alpha_eff (5401:00de: alpha + incidence +51h, 24.8 deg),
[bp-18h] q / 256 (52e0:0376), and the flight block's +66h lift gain and +7Eh wing gain (both 24.8). The lift is
+66h x +7Eh x alpha_eff x q (each product >> 8), in units of 256 N.

    python -I lift_terms.py STATE SECONDS OUT.txt [SI]     (SI: a flight block to keep, e.g. 996C)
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
import states  # noqa: E402


def s32(x):
    return x - 2 ** 32 if x >= 2 ** 31 else x


def main():
    state, secs, out_path = sys.argv[1], float(sys.argv[2]), sys.argv[3]
    keep = int(sys.argv[4], 16) if len(sys.argv) > 4 else None
    states.load(state)
    time.sleep(1.0)
    load = sc.strike_load()
    sc.stop_v86()
    sc.ex("BPDEL *")
    bplog.open_log()
    bid = bplog.add("%X:02E8" % (load + 0x4401), "M=SS:BP-2E,2E", "M=DS:SI,A0", resume=False)
    sc.ex("RUN")
    time.sleep(secs)
    sc.stop_v86()
    sc.ex("BPDEL *")
    sc.ex("RUN")
    out = open(out_path, "w")
    for line in open(bplog.LOG):
        m_si = re.search(r"ESI=([0-9A-F]+)", line)
        t = re.search(r"\bt=([\d.]+)", line)
        mems = re.findall(r"M\d=\S+?:\S+?:([0-9A-Fa-f]+)", line)
        if not m_si or len(mems) < 2 or "id=%d " % bid not in line:
            continue
        si = int(m_si.group(1), 16) & 0xFFFF
        if keep is not None and si != keep:
            continue
        loc = bytes.fromhex(mems[0])  # starts at bp-2Eh
        blk = bytes.fromhex(mems[1])
        alpha = s32(struct.unpack_from("<I", loc, 0x2E - 0x4)[0]) / 256.0
        q = s32(struct.unpack_from("<I", loc, 0x2E - 0x18)[0])  # already >> 8
        g66 = s32(struct.unpack_from("<I", blk, 0x66)[0])
        g7e = s32(struct.unpack_from("<I", blk, 0x7E)[0])
        incid = blk[0x51]
        lift = ((g66 * g7e) >> 8)
        lift = (lift * int(alpha * 256)) >> 8
        lift = (lift * q) >> 8
        mag = s32(struct.unpack_from("<I", loc, 0x2E - 0x2A)[0])  # [bp-2Ah], the lift magnitude as summed
        out.write("t %s %04X alpha_eff %6.2f incid %d q %d g66 %d (%.4f) g7e %d (%.3f) lift %.1f kN (local %.1f)\n" % (
            t.group(1) if t else "?", si, alpha, incid, q, g66, g66 / 256.0, g7e, g7e / 256.0,
            lift / 1000.0, mag / 1000.0))
    out.close()
    print("wrote", out_path)


if __name__ == "__main__":
    main()
