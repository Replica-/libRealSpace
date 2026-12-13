"""The original's alpha command (GOG 5401:0812) for every aircraft, as alpha_watch.py reads it for the player, with
logging breakpoints so the game runs on: at the return from the mass call (live load+4401h:0A22) the locals
    [bp-4] q (24.8), [bp-16h] the load demand MAX_G x stick / 16, [bp-36h] var38 (demand + cos pitch)
and the flight block (SI): +16h the command, +66h the lift gain, +6Ch MAX_G. Planes are named from their objects
(+51h = flight block).

    python -I alpha_all.py STATE SECONDS OUT.txt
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
import objects  # noqa: E402
import m2_watch  # noqa: E402


def s32(x):
    return x - 2 ** 32 if x >= 2 ** 31 else x


def main():
    state, secs, out_path = sys.argv[1], float(sys.argv[2]), sys.argv[3]
    states.load(state)
    time.sleep(1.0)
    a, _ = objects.read_ds()
    rows, player = objects.objects(a, {0x25F6: "plane"})
    load = sc.strike_load()
    ds = load + 0x6C4C
    sc.stop_v86()
    names = {}
    for p, *_ in rows:
        o = sc.mem("%X:%X" % (ds, p), 0x60)
        blk = struct.unpack_from("<H", o, 0x51)[0]
        names[blk] = "PLAYER" if p == player else m2_watch.name(a, p)
    sc.ex("BPDEL *")
    bplog.open_log()
    bid = bplog.add("%X:0A22" % (load + 0x4401), "M=SS:BP-38,38", "M=DS:SI,70", resume=False)
    sc.ex("RUN")
    time.sleep(secs)
    sc.stop_v86()
    sc.ex("BPDEL *")
    sc.ex("RUN")
    out = open(out_path, "w")
    for line in open(bplog.LOG):
        if "id=%d " % bid not in line:
            continue
        m_si = re.search(r"ESI=([0-9A-F]+)", line)
        mems = re.findall(r"M\d=\S+?:\S+?:([0-9A-Fa-f]+)", line)
        t = re.search(r"t=([\d.]+)", line)
        if not m_si or len(mems) < 2:
            continue
        si = int(m_si.group(1), 16) & 0xFFFF
        loc = bytes.fromhex(mems[0])
        blk = bytes.fromhex(mems[1])

        def local(off):  # [bp-off], the dump starting at bp-38h
            return s32(struct.unpack_from("<I", loc, 0x38 - off)[0])

        q = local(0x4) / 256.0
        demand = local(0x16) / 256.0
        var38 = local(0x36) / 256.0
        cmd = s32(struct.unpack_from("<I", blk, 0x16)[0]) / 256.0
        gain = s32(struct.unpack_from("<I", blk, 0x66)[0]) / 256.0
        maxg = struct.unpack_from("<H", blk, 0x6C)[0]
        out.write("t %s %-10s q %8.1f demand %6.2f var38 %6.2f cmd %7.2f gain %7.2f maxg %d\n" % (
            t.group(1) if t else "?", names.get(si, "%04X" % si), q, demand, var38, cmd, gain, maxg))
    out.close()
    print("wrote", out_path)


if __name__ == "__main__":
    main()
