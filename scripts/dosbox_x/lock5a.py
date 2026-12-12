"""MISN-5A lock test in the original (GAPS 15), from a save state and with logging breakpoints only.

    python -I lock5a.py STATE DS_OBJ [SECONDS] [--lock]

Loads the save state STATE (states.py; e.g. misn5a_tu20, saved when the three TU-20s are in), then guns the aircraft
DS_OBJ the way tu20_hits.py does: mid-air collisions off, the target put 300 m ahead of the player on the player's
flight path each cycle, the fire key held 0.3 s. Three logging breakpoints (bplog.py) watch it without stopping the
game:
  - the aircraft hit handler stub (load + 6B45h:0020), only for this target: the hit's partner and zone;
  - the kill handler stub (load + 6B42h:0020), only for this target;
  - the damage spread ovr079 stub (load + 6B25h:0020, file A5290), only for the record whose object word (+45h) is
    this target: the whole 47h-byte record as the call starts (max[23] +0, dmg[23] +17h, zone[23] +2Eh).
With --lock, at the first damage call the record's dmg[] is written to the locked state the remake's TU-20#7 reached
(lock_test.LOCKED_FULL systems full, the rest 0), so the next hits show whether GOG's spread adds anything to it.
Ends at the target's kill, when its vtable stops being an aircraft's, or after SECONDS (default 200).
"""
import math
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402
import bplog  # noqa: E402
import states  # noqa: E402
from lock_test import SLOTS, LOCKED_FULL  # noqa: E402
from tu20_hits import PLANE_VT, MIDAIR, ZONES  # noqa: E402

AHEAD = 300.0
HOLD = 0.3


def w(seg, off):
    return struct.unpack("<H", sc.mem("%X:%X" % (seg, off & 0xFFFF), 2))[0]


def record_text(rec):
    mx, dg = rec[0:23], rec[0x17:0x2E]
    return "damage %d/%d (%d%%): %s" % (sum(dg), sum(mx), 100 * sum(dg) // max(1, sum(mx)), " ".join(
        "%s=%d/%d" % (SLOTS[i], dg[i], mx[i]) for i in range(23) if mx[i]))


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    lock = "--lock" in sys.argv
    state, obj = args[0], int(args[1], 16)
    secs = float(args[2]) if len(args) > 2 else 200.0

    states.load(state)
    sc.stop_v86()
    load = sc.strike_load()
    ds = load + 0x6C4C
    if w(ds, obj) != PLANE_VT:
        print("object %04X is not an aircraft (vtable %04X)" % (obj, w(ds, obj)))
        sc.ex("RUN")
        return 1
    sc.ex("BPDEL *")
    midair = sc.mem("%X:%X" % (ds, MIDAIR), 1)[0]
    sc.ex("SM %X:%X 00" % (ds, MIDAIR))
    bplog.open_log()
    hit_id = bplog.add("%X:0020" % (load + 0x6B45), "IFW=SS:SP+8,%X" % obj, "M=SS:SP,10", resume=False)
    kill_id = bplog.add("%X:0020" % (load + 0x6B42), "IFW=SS:SP+8,%X" % obj, resume=False)
    dmg_spec = ("%X:0020" % (load + 0x6B25), "IFW=@SS:SP+4.45,%X" % obj, "M=@SS:SP+4,47", "M=SS:SP,C")
    # with --lock the first damage call stops the game (STOP), so the record is written before that call runs
    dmg_id = bplog.add(*dmg_spec, stop=lock, resume=False)
    print("state %s, target %04X, %s; log ids hit %d kill %d dmg %d" % (
        state, obj, "LOCK at the first damage call" if lock else "no lock (control)", hit_id, kill_id, dmg_id),
        flush=True)
    rd = bplog.Reader(from_start=True)

    def player_pos():
        p = w(ds, 0x5092)
        return struct.unpack("<iii", sc.mem("%X:%X" % (ds, p + 0x12), 12))

    prev = player_pos()
    sc.ex("RUN")
    t0 = time.time()
    hits = 0
    zones = {}
    locked = False
    result = "target still up"
    first_rec = last_rec = None
    done = False
    while time.time() - t0 < secs and not done:
        sc.stop_v86()
        for r in rd.lines():
            if r["id"] == hit_id:
                st = r["mem"][0][2]
                partner, a8 = struct.unpack_from("<HI", st, 0xA)
                vt = w(ds, partner)
                if vt == 0x3032:
                    hits += 1
                    z = a8 & 0xFF
                    zones[z] = zones.get(z, 0) + 1
            elif r["id"] == kill_id:
                result = "target killed"
                done = True
            elif r["id"] == dmg_id:
                seg, off, rec = r["mem"][0]
                st = r["mem"][1][2]
                amount, zone = struct.unpack_from("<HH", st, 8)
                if first_rec is None:
                    first_rec = (seg, off, rec)
                    print("record at %04X:%04X, first call: %s" % (seg, off, record_text(rec)), flush=True)
                last_rec = rec
                print("  dmg call %d (amount %d zone %s) before: %s" % (
                    r["hit"], amount, ZONES[zone & 0xFF] if (zone & 0xFF) < len(ZONES) else zone,
                    record_text(rec)), flush=True)
                if lock and not locked:
                    # the game is held at this call's stub entry by the STOP breakpoint
                    cs_ip = sc.regs("CS EIP")
                    if cs_ip[0] != load + 0x6B25 or (cs_ip[1] & 0xFFFF) != 0x20:
                        print("  not stopped at the damage call (%04X:%04X): no lock" % tuple(cs_ip), flush=True)
                        break
                    for i in range(23):
                        want = rec[i] if SLOTS[i] in LOCKED_FULL else 0
                        sc.ex("SM %X:%X %02X" % (seg, off + 0x17 + i, want))
                    locked = True
                    now = sc.mem("%X:%X" % (seg, off), 0x47)
                    print("  record written to the locked state before this call runs: %s" % record_text(now),
                          flush=True)
                    bplog.delete(dmg_id)
                    dmg_id = bplog.add(*dmg_spec, resume=False)
        if done:
            break
        if w(ds, obj) != PLANE_VT:
            result = "target vtable %04X" % w(ds, obj)
            break
        cur = player_pos()
        v = [cur[i] - prev[i] for i in range(3)]
        n = math.sqrt(sum(c * c for c in v)) or 1.0
        target = [int(cur[i] + v[i] / n * AHEAD * 256) for i in range(3)]
        sc.ex("SM %X:%X %s" % (ds, obj + 0x12, " ".join("%02X" % c for c in struct.pack("<iii", *target))))
        prev = cur
        sc.ex("RUN")
        sc.key(0x39, HOLD)
    sc.stop_v86()
    if first_rec:
        seg, off, _ = first_rec
        print("record at the end: %s" % record_text(sc.mem("%X:%X" % (seg, off), 0x47)), flush=True)
    for i in (hit_id, kill_id, dmg_id):
        bplog.delete(i)
    sc.ex("SM %X:%X %02X" % (ds, MIDAIR, midair))
    sc.ex("RUN")
    print("%s after %.1f s: %d gun hits, by zone %s" % (
        result, time.time() - t0, hits, {ZONES[z] if z < len(ZONES) else z: c for z, c in sorted(zones.items())}),
        flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
