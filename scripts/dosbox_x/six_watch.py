"""Who marks the player's six in the running original, and what the wingman does about it (MISN-5B, GAPS item 22).

Logging breakpoints (the game runs on): the two writers of the tail threat DS:5096 (the pursuit tick 16e0:0100 and
the attack tick's aim helper 1499:0610; AX = the enemy's world object), the radio call 1911:129a (pilot far, to,
code, forced on the stack) and the follow order's air-engaged state 1911:090e. Prints the aircraft names first
(world object, pilot record), then the decoded lines as they come.

    python -I six_watch.py SECONDS [OUT]        (after states.py load, or in flight)
"""
import os
import re
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402
import objects  # noqa: E402
import m2_watch  # noqa: E402
import bplog  # noqa: E402

LINE = re.compile(r"id=(\d+).*? t=([\d.]+).*?CS:EIP=([0-9A-F]+):([0-9A-F]+) EAX=([0-9A-F]+)")
MEM = re.compile(r"M0=[0-9A-F]+:[0-9A-F]+:([0-9A-F]+)")


def main():
    secs = float(sys.argv[1])
    out = open(sys.argv[2], "w") if len(sys.argv) > 2 else sys.stdout
    a, _ = objects.read_ds()
    rows, player = objects.objects(a, {0x25F6: "plane"})
    load = objects._cache["load"]
    ds = load + 0x6C4C
    names, pilots = {}, {}
    sc.stop_v86()
    for p, *_ in rows:
        o = sc.mem("%X:%X" % (ds, p), 0x60)
        poff, pseg = struct.unpack_from("<HH", o, 0x55)
        name = "PLAYER" if p == player else m2_watch.name(a, p)
        names[p] = name
        if pseg:
            pilots[(pseg, poff)] = name
        print("obj %04X pilot %04X:%04X %s" % (p, pseg, poff, name), file=out)
    bplog.open_log()
    kinds = {}
    kinds[bplog.add("%04X:0105" % (load + 0x06E0), "M=SS:SP,4", resume=False)] = "six by pursuit"
    kinds[bplog.add("%04X:0615" % (load + 0x0499), "M=SS:SP,4", resume=False)] = "six by attack aim"
    kinds[bplog.add("%04X:129A" % (load + 0x0911), "M=SS:SP,0E", resume=False)] = "radio"
    kinds[bplog.add("%04X:090E" % (load + 0x0911), "M=SS:SP,8", resume=False)] = "air-engaged"
    sc.ex("RUN")
    t0 = time.time()
    pos = 0
    last_air = {}
    while time.time() - t0 < secs:
        time.sleep(1.0)
        if not os.path.exists(bplog.LOG):
            continue
        with open(bplog.LOG) as f:
            f.seek(pos)
            data = f.read()
            pos = f.tell()
        for ln in data.splitlines():
            m = LINE.search(ln)
            if not m:
                continue
            kind = kinds.get(int(m.group(1)), "?")
            t = float(m.group(2)) / 1000.0
            ax = int(m.group(5), 16) & 0xFFFF
            mm = MEM.search(ln)
            st = bytes.fromhex(mm.group(1)) if mm else b""
            if kind.startswith("six"):
                if len(st) >= 4:   # the return point: 5096h and the object are still on the stack
                    ax = struct.unpack_from("<H", st, 2)[0]
                print("%9.2f %-18s %s" % (t, kind, names.get(ax, "%04X" % ax)), file=out)
            elif kind == "radio" and len(st) >= 14:
                poff, pseg, to, code, forced = struct.unpack_from("<HHHHH", st, 4)
                print("%9.2f radio %-10s code %02X to %04X forced %d" % (
                    t, pilots.get((pseg, poff), "%04X:%04X" % (pseg, poff)), code & 0xFF, to, forced & 0xFF),
                    file=out)
            elif kind == "air-engaged" and len(st) >= 8:
                poff, pseg = struct.unpack_from("<HH", st, 4)
                who = pilots.get((pseg, poff), "%04X:%04X" % (pseg, poff))
                if t - last_air.get(who, -99) > 2.0:   # one line per engagement stretch
                    print("%9.2f air-engaged %s" % (t, who), file=out)
                last_air[who] = t
        out.flush()
    sc.stop_v86()
    sc.ex("BPDEL *")
    sc.ex("RUN")


if __name__ == "__main__":
    main()
