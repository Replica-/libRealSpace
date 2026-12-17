"""GOG's AI stick controller inputs per frame in the original (GAPS item 25): fly the mission from its start with
m3c_watch.py's keys, arm a logging breakpoint ARM seconds after the flight starts at 13fc:0323 (the controller
13fc:031c, after 13fc:0217 has worked out the turn angle), keep it SECONDS, then name the pilots (world object +55h)
and write per AI and frame: emulated time, current pitch / pitch target (4E87 / 4E89), current bank / bank target
(4E8B / 4E8D) and the turn angle 4E8F (whole degrees; GOG_AI_BEHAVIOURS.md, the controller globals).

    python -I ctl_log.py ARM SECONDS OUT.txt        (after start.py MISSION; e.g. 48 40 for MISN-5C's Mirages)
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


def main():
    arm, secs, out_path = float(sys.argv[1]), float(sys.argv[2]), sys.argv[3]
    time.sleep(55)  # polling while the game loads breaks it
    while m.frame() < 1:
        time.sleep(5)
    t0 = time.time()
    pending = list(KEYS)
    armed = False
    exit_ids = []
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
            ctl_id = bplog.add("%X:0323" % (load + 0x03FC), "M=SS:BP+6,4", "M=DS:4E87,0A", resume=False)
            # the force sum's return (force_all.py): flight block SI, +04h pitch rate, +08h roll rate (24.8 deg/s)
            bplog.add("%X:0712" % (load + 0x4401), "M=DS:SI,0C", resume=False)
            # after the steering, at the returns of the turn 0373 (0333), the pitch hold 055e (0347) and the bank hold
            # 0674 (035b): the targets it worked out (bank target 4E8D). This core stops only at block starts, and
            # 0371 / the jumps' targets are reached inside blocks
            exit_ids = [bplog.add("%X:%s" % (load + 0x03FC, off), "M=SS:BP+6,4", "M=DS:4E87,0A", resume=False)
                        for off in ("0333", "0347", "035B")]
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
    blocks = {}
    for p, *_ in rows:
        o = sc.mem("%X:%X" % (ds, p), 0x60)
        who = "PLAYER" if p == player else m2_watch.name(a, p)
        names[struct.unpack_from("<HH", o, 0x55)] = who
        blocks[struct.unpack_from("<H", o, 0x51)[0] - 0xAF] = who  # +51h points AFh past the flight block
    sc.ex("RUN")
    out = open(out_path, "w")
    out.write("pilots: %s\n" % " ".join("%04X:%04X=%s" % (k[1], k[0], v) for k, v in sorted(names.items())))
    for line in open(bplog.LOG):
        t = re.search(r" t=([\d.]+)", line)
        mems = re.findall(r"M\d=\S+?:\S+?:([0-9A-Fa-f]+)", line)
        if not t or not mems:
            continue
        is_exit = any("id=%d " % i in line for i in exit_ids)
        if "id=%d " % ctl_id not in line and not is_exit:
            si = int(re.search(r"ESI=([0-9A-F]+)", line).group(1), 16) & 0xFFFF
            blk = bytes.fromhex(mems[0])
            out.write("t %s %-10s rates pitch %6.1f roll %6.1f\n" % (
                t.group(1), blocks.get(si, "%04X" % si), struct.unpack_from("<i", blk, 4)[0] / 256.0,
                struct.unpack_from("<i", blk, 8)[0] / 256.0))
            continue
        if len(mems) < 2:
            continue
        pil = struct.unpack("<HH", bytes.fromhex(mems[0]))
        cp, pt, cb, bt, ta = struct.unpack("<hhhhh", bytes.fromhex(mems[1]))
        out.write("t %s %-10s %s %4d -> %4d bank %4d -> %4d turn %4d\n" % (
            t.group(1), "exit " if is_exit else "pitch", names.get(pil, "%04X:%04X" % (pil[1], pil[0])), cp, pt, cb, bt, ta))
    out.close()
    print("wrote", out_path)


if __name__ == "__main__":
    main()
