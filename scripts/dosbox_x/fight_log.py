"""AI missile launches and hits in the original's fight (MISN-5C's Mirages, GAPS item 26): fly the mission from its
start with m3c_watch.py's keys, arm logging breakpoints ARM seconds after the flight starts, keep them SECONDS, then
name the shooters and write one line per event:

- launch: the attack method 167c:0a8a once 3922:10fe has launched (returned non-zero), at 167c:0c0d; the attack
  object is the method's far argument (SS:BP+6), its +0Dh the shooter's pilot (+E0h its clock), +12h the missiles
  fired so far (incremented right after), +14h the weapon flags;
- hit / kill: the aircraft hit handler's and the kill handler's stubs (hit_watch.py: load + 6B45h / 6B42h, IP 0020);
  the stack holds the far return, the hit object's far pointer, the hit object's DS pointer and the partner's.

    python -I fight_log.py ARM SECONDS OUT.txt        (after start.py MISN-5C; e.g. 48 60)
    python -I fight_log.py --post OUT.txt             (write OUT again from the last log, the game still running)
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
    if sys.argv[1] == "--post":
        # the flight is over but the writing failed: read the log again (ids in the order main() adds them)
        post(sys.argv[2], {1: "launch", 2: "hit", 3: "kill", 4: "try"})
        return
    arm, secs, out_path = float(sys.argv[1]), float(sys.argv[2]), sys.argv[3]
    time.sleep(55)  # polling while the game loads breaks it
    while m.frame() < 1:
        time.sleep(5)
    t0 = time.time()
    pending = list(KEYS)
    armed = False
    ids = {}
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
            ids[bplog.add("%X:0C0D" % (load + 0x067C), "M=SS:BP+6,4", resume=False)] = "launch"
            ids[bplog.add("%X:0020" % (load + 0x6B45), "M=SS:SP,0C", resume=False)] = "hit"
            ids[bplog.add("%X:0020" % (load + 0x6B42), "M=SS:SP,0C", resume=False)] = "kill"
            # every launch attempt: 3922:10fe's return (AX non-zero = the seeker has a target)
            ids[bplog.add("%X:0C01" % (load + 0x067C), "M=SS:BP+6,4", resume=False)] = "try"
            sc.ex("RUN")
            armed = True
            print("%6.1f s armed" % (time.time() - t0), flush=True)
    time.sleep(max(0.0, arm + secs - (time.time() - t0)))
    sc.stop_v86()
    sc.ex("BPDEL *")
    sc.ex("RUN")
    time.sleep(1)
    post(out_path, ids)


def post(out_path, ids):
    os.makedirs(os.path.dirname(os.path.abspath(out_path)), exist_ok=True)
    a, _ = objects.read_ds()
    rows, player = objects.objects(a, {0x25F6: "plane"})
    ds = objects._cache["load"] + 0x6C4C
    pilots, near = {}, {}
    sc.stop_v86()
    for p, *_ in rows:
        o = sc.mem("%X:%X" % (ds, p), 0x60)
        who = "PLAYER" if p == player else m2_watch.name(a, p)
        pilots[struct.unpack_from("<HH", o, 0x55)] = who
        near[p] = who
    events = []
    for line in open(bplog.LOG):
        t = re.search(r" t=([\d.]+)", line)
        i = re.search(r"id=(\d+) ", line)
        mems = re.findall(r"M\d=\S+?:\S+?:([0-9A-Fa-f]+)", line)
        if not t or not i or not mems:
            continue
        what = ids.get(int(i.group(1)), "?")
        blob = bytes.fromhex(mems[0])
        if what in ("launch", "try"):
            aoff, aseg = struct.unpack_from("<HH", blob, 0)
            att = sc.mem("%X:%X" % (aseg, aoff), 0x20)
            poff, pseg = struct.unpack_from("<HH", att, 0x0D)
            who = pilots.get((poff, pseg), "%04X:%04X" % (pseg, poff))
            if what == "try":
                ax = int(re.search(r"EAX=([0-9A-F]+)", line).group(1), 16) & 0xFFFF
                events.append("t %s try    %-10s seeker %04X" % (t.group(1), who, ax))
                continue
            clock = struct.unpack("<i", sc.mem("%X:%X" % (pseg, poff + 0xE0), 4))[0] / 256.0
            events.append("t %s launch %-10s flags %04X fired_before %d (shooter's clock now %.1f)" % (
                t.group(1), who, struct.unpack_from("<H", att, 0x14)[0], att[0x12], clock))
        else:
            _, _, ooff, oseg, a4, a6 = struct.unpack_from("<6H", blob, 0)
            vt = struct.unpack("<H", sc.mem("%X:%X" % (ds, a6), 2))[0]
            events.append("t %s %-6s %-10s partner %04X vtable %04X" % (
                t.group(1), what, near.get(a4, "%04X" % a4), a6, vt))
    sc.ex("RUN")
    with open(out_path, "w") as out:
        out.write("objects: %s\n" % " ".join("%04X=%s" % (k, v) for k, v in sorted(near.items())))
        out.write("\n".join(events) + "\n")
    print("wrote", out_path, len(events), "events")


if __name__ == "__main__":
    main()
