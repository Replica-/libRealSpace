"""ctl_log.py from a saved state (GAPS item 40): load STATE, log GOG's AI stick controller inputs at 13fc:0323 for
SECONDS (current pitch / pitch target, current bank / bank target, turn angle, whole degrees) and the force sum's
pitch / roll rates (5401:0712), then name the pilots and flight blocks as ctl_log.py does.

    python -I ctl_state.py STATE SECONDS OUT.txt        (e.g. misn9b_jump1 25 out/m9b/ctl1.txt)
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
import states  # noqa: E402
import m2_watch  # noqa: E402


def main():
    state, secs, out_path = sys.argv[1], float(sys.argv[2]), sys.argv[3]
    states.load(state)
    time.sleep(1.0)
    load = sc.strike_load()
    sc.stop_v86()
    sc.ex("BPDEL *")
    bplog.open_log()
    ctl_id = bplog.add("%X:0323" % (load + 0x03FC), "M=SS:BP+6,4", "M=DS:4E87,0A", resume=False)
    # the force sum's return (force_all.py): flight block SI, +04h pitch rate, +08h roll rate (24.8 deg/s),
    # +16h the alpha command
    bplog.add("%X:0712" % (load + 0x4401), "M=DS:SI,1A", resume=False)
    sc.ex("RUN")
    time.sleep(secs)
    sc.stop_v86()
    sc.ex("BPDEL *")
    sc.ex("RUN")
    time.sleep(1)
    a, _ = objects.read_ds()
    rows, player = objects.objects(a, {0x25F6: "plane"})
    ds = objects._cache["load"] + 0x6C4C
    names = {}
    sc.stop_v86()
    blocks = {}
    for p, *_ in rows:
        o = sc.mem("%X:%X" % (ds, p), 0x60)
        who = "PLAYER" if p == player else m2_watch.name(a, p)
        names[struct.unpack_from("<HH", o, 0x55)] = who
        blocks[struct.unpack_from("<H", o, 0x51)[0] - 0xAF] = who  # +51h points AFh past the flight block
    sc.ex("RUN")
    out = open(out_path, "w")
    out.write("pilots: %s\n" % " ".join("%04X:%04X=%s" % (k[1], k[0], v) for k, v in sorted(names.items())))
    out.write("blocks: %s\n" % " ".join("%04X=%s" % kv for kv in sorted(blocks.items())))
    for line in open(bplog.LOG):
        t = re.search(r" t=([\d.]+)", line)
        mems = re.findall(r"M\d=\S+?:\S+?:([0-9A-Fa-f]+)", line)
        if not t or not mems:
            continue
        if "id=%d " % ctl_id not in line:
            si = int(re.search(r"ESI=([0-9A-F]+)", line).group(1), 16) & 0xFFFF
            blk = bytes.fromhex(mems[0])
            out.write("t %s %-10s rates pitch %6.1f roll %6.1f cmd %6.2f\n" % (
                t.group(1), blocks.get(si, "%04X" % si), struct.unpack_from("<i", blk, 4)[0] / 256.0,
                struct.unpack_from("<i", blk, 8)[0] / 256.0, struct.unpack_from("<i", blk, 0x16)[0] / 256.0))
            continue
        if len(mems) < 2:
            continue
        pil = struct.unpack("<HH", bytes.fromhex(mems[0]))
        cp, pt, cb, bt, ta = struct.unpack("<hhhhh", bytes.fromhex(mems[1]))
        out.write("t %s %-10s pitch %4d -> %4d bank %4d -> %4d turn %4d\n" % (
            t.group(1), names.get(pil, "%04X:%04X" % (pil[1], pil[0])), cp, pt, cb, bt, ta))
    out.close()
    print("wrote", out_path)


if __name__ == "__main__":
    main()
