"""Who fires guns and who fires missiles in a mission of the original (GOG build): which aircraft shoot at whom.

Flies the mission hands-off with m3c_watch.py's keys (take-off, then the autopilot jumps; the player is not
steered), arms logging breakpoints ARM seconds after the flight starts, keeps them SECONDS, then names the shooters
and writes one line per shooter plus the raw events:

- gun frame: the attack tick 167c:0a8a's gun branch at 167c:0b8d (reached each frame the trigger is held; the
  attack object is the method's far argument SS:BP+6, its +0Dh the shooter's pilot, +14h the weapon flags);
- missile launch: 167c:0c0d (a launch that succeeded, as fight_log.py);
- hit: the aircraft hit handler's stub (load + 6B45h, IP 0020), the partner's vtable 3032h being a gun round.

A burst is the run of gun frames of one shooter with gaps under 1.5 s of game clock.

    python -I scripts/dosbox_x/bridge.py            (running in the background)
    python scripts/dosbox_x/start.py MISN-1A
    python -I scripts/dosbox_x/gun_scan.py ARM SECONDS OUT.txt
    python -I scripts/dosbox_x/gun_scan.py --post OUT.txt    (write OUT again from the last log)
"""
import json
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
        post(sys.argv[2])
        return
    arm, secs, out_path = float(sys.argv[1]), float(sys.argv[2]), sys.argv[3]
    # GUN_NOKEYS=1: no take-off or autopilot keys (a flight that starts in the air, e.g. the training dogfight; start it
    # by hand and run this at once: it waits for the frame counter)
    nokeys = os.environ.get("GUN_NOKEYS") == "1"
    time.sleep(5 if nokeys else 55)  # polling while the game loads breaks it
    while m.frame() < 1:
        time.sleep(5)
    t0 = time.time()
    names = {}
    pending = [] if nokeys else list(KEYS)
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
            got = [
                # the attack object (far pointer at SS:BP+6) is dumped at the hit: it is freed after its attack
                bplog.add("%X:0B8D" % (load + 0x067C), "M=@SS:BP+6,24", resume=False),
                bplog.add("%X:0C0D" % (load + 0x067C), "M=@SS:BP+6,24", resume=False),
                bplog.add("%X:0020" % (load + 0x6B45), "M=SS:SP,0C", resume=False),
                # the kill handler's stub (ovr088 sub_9D770, load + 6B42h): like the hit stub, the far return, then
                # arg_0 far pointer, arg_4 the dying object's DS pointer, arg_6 the partner's (hit_watch.py)
                bplog.add("%X:0020" % (load + 0x6B42), "M=SS:SP,0C", resume=False),
            ]
            # the ids the logging breakpoints were given, kept for --post
            with open(bplog.LOG + ".ids", "w") as f:
                f.write(" ".join("%d=%s" % (i, k) for i, k in zip(got, ("gun", "launch", "hit", "kill"))))
            names.clear()
            sc.ex("RUN")
            armed = True
            print("%6.1f s armed" % (time.time() - t0), flush=True)
    # every 3 s the object names are noted (an object that dies is freed, and its name with it): DS pointer -> name,
    # pilot far pointer -> name, kept for --post
    while time.time() - t0 < arm + secs:
        time.sleep(3)
        try:
            a, _ = objects.read_ds()
            rows, player = objects.objects(a, {0x25F6: "plane"})
            for p, *_ in rows:
                who = "PLAYER" if p == player else m2_watch.name(a, p)
                names["p%04X" % p] = who
                names["f%04X:%04X" % struct.unpack_from("<HH", a, p + 0x55)[::-1]] = who
            sc.ex("RUN")
        except Exception as e:  # the game is busy loading
            print("name sample failed:", e, flush=True)
            try:
                sc.ex("RUN")
            except Exception:
                pass
    with open(bplog.LOG + ".names", "w") as f:
        json.dump(names, f)
    sc.stop_v86()
    sc.ex("BPDEL *")
    sc.ex("RUN")
    time.sleep(1)
    post(out_path)


def post(out_path):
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
    ids = dict((int(p.split("=")[0]), p.split("=")[1]) for p in open(bplog.LOG + ".ids").read().split())
    # names noted during the run (dead objects are freed and lose theirs); what is alive now wins
    try:
        noted = json.load(open(bplog.LOG + ".names"))
    except (OSError, ValueError):
        noted = {}
    for k, v in noted.items():
        if k[0] == "p":
            near.setdefault(int(k[1:], 16), v)
        else:
            seg, off = k[1:].split(":")
            pilots.setdefault((int(off, 16), int(seg, 16)), v)
    events = []  # (t ms, kind, who, extra)
    for line in open(bplog.LOG):
        t = re.search(r" t=([\d.]+)", line)
        i = re.search(r"id=(\d+) ", line)
        mems = re.findall(r"M\d=\S+?:\S+?:([0-9A-Fa-f]+)", line)
        if not t or not i or not mems:
            continue
        what = ids.get(int(i.group(1)), "?")
        blob = bytes.fromhex(mems[0])
        if what in ("gun", "launch"):
            poff, pseg = struct.unpack_from("<HH", blob, 0x0D)  # the attack object's +0Dh: the shooter's pilot
            who = pilots.get((poff, pseg), "%04X:%04X" % (pseg, poff))
            events.append((float(t.group(1)), what, who, "flags %04X" % struct.unpack_from("<H", blob, 0x14)[0]))
        else:
            _, _, ooff, oseg, a4, a6 = struct.unpack_from("<6H", blob, 0)
            vt = struct.unpack("<H", sc.mem("%X:%X" % (ds, a6), 2))[0]
            kind = {0x3032: "gun round", 0x1990: "terrain"}.get(vt, "vtable %04X" % vt)
            events.append((float(t.group(1)), what, near.get(a4, "%04X" % a4), kind))
    sc.ex("RUN")
    # per shooter: gun frames, bursts, missiles
    shooters = {}
    for t, what, who, extra in events:
        s = shooters.setdefault(who, {"frames": 0, "bursts": 0, "last": None, "missiles": 0, "hits_gun": 0, "hits_other": 0})
        if what == "gun":
            if s["last"] is None or t - s["last"] > 1500.0:
                s["bursts"] += 1
            s["last"] = t
            s["frames"] += 1
        elif what == "launch":
            s["missiles"] += 1
        elif what == "kill":
            pass
        else:
            if extra == "gun round":
                s["hits_gun"] += 1
            else:
                s["hits_other"] += 1
    with open(out_path, "w") as out:
        out.write("objects: %s\n" % " ".join("%04X=%s" % (k, v) for k, v in sorted(near.items())))
        out.write("shooter\tgun_frames\tgun_bursts\tmissiles\t(hits taken: gun rounds / other)\n")
        for who, s in sorted(shooters.items()):
            out.write("%s\t%d\t%d\t%d\t(%d / %d)\n" % (who, s["frames"], s["bursts"], s["missiles"], s["hits_gun"], s["hits_other"]))
        # how each death came about: the partner of the last hit on the victim in the 2 s before the kill
        out.write("--- kills (victim, game clock s, last hits in the 2 s before)\n")
        for t, what, who, extra in events:
            if what != "kill":
                continue
            before = [e[3] for e in events if e[1] == "hit" and e[2] == who and 0 <= t - e[0] <= 2000]
            out.write("KILL\t%s\t%.1f\t%s\n" % (who, t / 1000.0, ",".join(sorted(set(before))) or "no hit"))
        out.write("--- events\n")
        for t, what, who, extra in events:
            out.write("t %.0f %-6s %-10s %s\n" % (t, what, who, extra))
    print("wrote", out_path, len(events), "events")


if __name__ == "__main__":
    main()
