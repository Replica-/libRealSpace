"""Gun one aircraft in the running original and count the hits it takes until it goes down (GAPS 12: GOG's damage
spread, the remake's campaign_check SC_GUN_TEST counterpart: 6-28 player rounds per TU-20 there).

Mid-air collisions are switched off first (options record +66h, DS:5104h = 0) so the target cannot die by running
into the player (tu20_gun.py's first try: its TU-20s also went down with the fire key never pressed). Every cycle the
target is put AHEAD metres in front of the player along the player's flight path (the last two positions) and the
fire key (Space, 39h) is held HOLD seconds, unless --nofire (the control run). Breakpoints on the aircraft hit /
kill handler stubs (load + 6B45h / 6B42h, IP 0020h, see hit_watch.py) log every hit with its partner's vtable (the
round, missile or terrain), so only the hits on the target are counted. Ends when the target's vtable stops being an
aircraft's (25F6h), on its kill call, or after SECONDS. DS:5104h is put back at the end.
The hit's arg8 low byte is the touched part's zone code (the damage routine ovr079, file A5290, takes the systems
whose slot zone byte matches; names at file offset 70FC0h in 8-byte rows): 0 COCKPIT, 1 FUSELAGE, 2 LWING, 3 RWING,
4 ELEVATOR, 5 TAIL, 6 BIGSPHER (no part: drawn 1 / 1 / 2 / 3 there); the byte above it is junk from a pushed byte.

With --astern the player's orientation (object +2Ch, 3x3 int32 8.8, the persistent matrix the flight model
rotates in place) is copied onto the target every cycle as well, so the rounds come from dead astern (the remake's
debugger `gunat DIST FRAMES NAME astern` does the same); the angle the target's nose had turned away from the
player's since the last copy is logged every 20 cycles.

    python -I tu20_hits.py SECONDS DS_OBJ [AHEAD_M] [HOLD_S] [--nofire] [--astern] [--record] [--lock]   (DS_OBJ in hex, from objects.py)
"""
import math
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402
import lock_test as lock_lib  # noqa: E402

PLANE_VT = 0x25F6
IP = 0x0020
MIDAIR = 0x5104
ZONES = ["COCKPIT", "FUSELAGE", "LWING", "RWING", "ELEVATOR", "TAIL", "BIGSPHER"]


def w(seg, off):
    return struct.unpack("<H", sc.mem("%X:%X" % (seg, off & 0xFFFF), 2))[0]


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    fire = "--nofire" not in sys.argv
    astern = "--astern" in sys.argv
    # --record: also break at the damage spread (ovr079) and print the target's damage record on each of its calls;
    # --lock: on the first one, write the locked state the remake reached (lock_test.LOCKED_FULL) before it runs
    lock = "--lock" in sys.argv
    record = lock or "--record" in sys.argv
    drift = []
    secs = float(args[0])
    obj = int(args[1], 16)
    ahead = float(args[2]) if len(args) > 2 else 300.0
    hold = float(args[3]) if len(args) > 3 else 0.3
    sc.stop_v86()
    load = sc.strike_load()
    delta = sc.data_delta()
    ds = load + 0x6C4C
    stubs = {load + 0x6B45: "hit", load + 0x6B42: "kill"}
    if record:
        stubs[load + 0x6B25] = "dmg"  # ovr079 damage spread (stub image 6B250, entry 0 at +20h -> file A5290)
    state = {"locked": False}
    midair = sc.mem("%X:%X" % (ds, MIDAIR), 1)[0]
    sc.ex("SM %X:%X 00" % (ds, MIDAIR))
    print("mid-air collisions byte was %d, now 0; target %04X vtable %04X; %s" % (
        midair, obj, w(ds, obj), "firing" if fire else "control run, no firing"), flush=True)

    def arm():
        sc.ex("BPDEL *")
        for cs in stubs:
            sc.ex("BP %04X:%04X" % (cs, IP))

    def player_pos():
        p = w(ds, 0x5092)
        return struct.unpack("<iii", sc.mem("%X:%X" % (ds, p + 0x12), 12))

    def at_stub():
        r = sc.regs("CS EIP")
        if r[0] in stubs and (r[1] & 0xFFFF) == IP and r == sc.regs("CS EIP"):
            return stubs[r[0]]
        return None

    dmg_cs = load + 0x6B25

    def take_call(what):
        """Log the handler call the game is stopped at, run to its return point, re-arm. True if it is the
        target's kill."""
        if what == "dmg":
            handle_dmg()
            arm()
            return False, 0, 0
        ss, sp = sc.regs("SS ESP")
        st = sc.mem("%X:%X" % (ss, sp & 0xFFFF), 0x10)
        ret_ip, ret_cs, obj_off, obj_seg, a4, a6, a8 = struct.unpack_from("<HHHHHHI", st, 0)
        return take_handler(what, st, ret_ip, ret_cs, obj_off, obj_seg, a4, a6, a8)

    def handle_dmg():
        """The damage spread call the game is stopped at (its stub entry): print / lock the target's record, run
        to the call's return point. Leaves no breakpoint set."""
        ss, sp = sc.regs("SS ESP")
        st = sc.mem("%X:%X" % (ss, sp & 0xFFFF), 0x10)
        ret_ip, ret_cs, obj_off, obj_seg, a4, a6, a8 = struct.unpack_from("<HHHHHHI", st, 0)
        if True:
            # far record (max[23] +0, dmg[23] +17h, zone[23] +2Eh, object +45h), then the damage word and the zone
            rec = sc.mem("%X:%X" % (obj_seg, obj_off), 0x47)
            mine = struct.unpack_from("<H", rec, 0x45)[0] == obj
            if not mine:
                print("dmg call (not the target): record %04X:%04X object %04X damage %d zone %d stack %s" % (
                    obj_seg, obj_off, struct.unpack_from("<H", rec, 0x45)[0], a4, a6 & 0xFF, st.hex()), flush=True)
            if mine:
                if lock and not state["locked"]:
                    for i in range(23):
                        want = rec[i] if lock_lib.SLOTS[i] in lock_lib.LOCKED_FULL else 0
                        sc.ex("SM %X:%X %02X" % (obj_seg, obj_off + 0x17 + i, want))
                    state["locked"] = True
                    print("record %04X:%04X written to the locked state" % (obj_seg, obj_off), flush=True)
                    rec = sc.mem("%X:%X" % (obj_seg, obj_off), 0x47)
                mx, dg = rec[0:23], rec[0x17:0x2E]
                print("dmg call damage %d zone %d: record %04X:%04X damage %d/%d (%d%%) dmg %s" % (
                    a4, a6 & 0xFF, obj_seg, obj_off, sum(dg), sum(mx), 100 * sum(dg) // max(1, sum(mx)),
                    " ".join("%s=%d/%d" % (lock_lib.SLOTS[i], dg[i], mx[i]) for i in range(23) if mx[i])), flush=True)
            sc.ex("BPDEL *")
            sc.ex("BP %04X:%04X" % (ret_cs, ret_ip))
            sc.ex("RUN")
            t1 = time.time()
            while time.time() - t1 < 10:
                time.sleep(0.1)
                r = sc.regs("CS EIP")
                if r[0] == ret_cs and (r[1] & 0xFFFF) == ret_ip and r == sc.regs("CS EIP"):
                    break
            if mine:
                dg = sc.mem("%X:%X" % (obj_seg, obj_off + 0x17), 23)
                print("   after: damage %d" % sum(dg), flush=True)
            sc.ex("BPDEL *")

    def take_handler(what, st, ret_ip, ret_cs, obj_off, obj_seg, a4, a6, a8):
        vt = w(ds, a6)
        f = sc.frame_counter(delta)
        mine = a4 == obj
        zone = a8 & 0xFF
        rel = ""
        if what == "hit" and mine and vt == 0x3032:
            # the round in the target's frame (matrix +2Ch rows: x right, y nose, z up, as the EXTE file)
            tp = struct.unpack("<3i", sc.mem("%X:%X" % (ds, a4 + 0x12), 12))
            rp = struct.unpack("<3i", sc.mem("%X:%X" % (ds, a6 + 0x12), 12))
            m = struct.unpack("<9i", sc.mem("%X:%X" % (ds, a4 + 0x2C), 36))
            d = [(rp[i] - tp[i]) / 256.0 for i in range(3)]
            loc = [sum(d[i] * m[3 * r + i] for i in range(3)) / 256.0 for r in range(3)]
            rel = " round at right %.1f nose %.1f up %.1f" % tuple(loc)
        print("%s frame %d hit object %04X partner %04X vtable %04X arg8 %08X %s%s%s" % (
            what, f, a4, a6, vt, a8, ZONES[zone] if what == "hit" and zone < len(ZONES) else "", rel,
            "  <- target" if mine else ""), flush=True)

        def to_return():
            sc.ex("BPDEL *")
            sc.ex("BP %04X:%04X" % (ret_cs, ret_ip))
            # the hit handler calls the damage spread on its way: keep its stub armed (--record)
            if record:
                sc.ex("BP %04X:%04X" % (dmg_cs, IP))
            sc.ex("RUN")

        to_return()
        t1 = time.time()
        while time.time() - t1 < 10:
            time.sleep(0.1)
            r = sc.regs("CS EIP")
            if r != sc.regs("CS EIP"):
                continue
            if r[0] == ret_cs and (r[1] & 0xFFFF) == ret_ip:
                break
            if record and r[0] == dmg_cs and (r[1] & 0xFFFF) == IP:
                handle_dmg()
                to_return()
                t1 = time.time()
        arm()
        return mine, vt, zone

    hits = {}
    zones = {}
    prev = player_pos()
    f0 = sc.frame_counter(delta)
    arm()
    sc.ex("RUN")
    t0 = time.time()
    cycles = 0
    result = "target still up"
    while time.time() - t0 < secs:
        sc.stop_v86()
        what = at_stub()
        if what is not None:
            mine, vt, zone = take_call(what)
            if mine and what == "hit":
                hits[vt] = hits.get(vt, 0) + 1
                if vt == 0x3032:
                    zones[zone] = zones.get(zone, 0) + 1
            if mine and what == "kill":
                result = "target killed"
                break
            sc.ex("RUN")
            continue
        vt = w(ds, obj)
        if vt != PLANE_VT:
            result = "target vtable %04X" % vt
            break
        cur = player_pos()
        v = [cur[i] - prev[i] for i in range(3)]
        n = math.sqrt(sum(c * c for c in v)) or 1.0
        target = [int(cur[i] + v[i] / n * ahead * 256) for i in range(3)]
        sc.ex("SM %X:%X %s" % (ds, obj + 0x12, " ".join("%02X" % c for c in struct.pack("<iii", *target))))
        if astern:
            p = w(ds, 0x5092)
            pm = sc.mem("%X:%X" % (ds, p + 0x2C), 36)
            tm = sc.mem("%X:%X" % (ds, obj + 0x2C), 36)
            a = struct.unpack("<9i", pm)
            b = struct.unpack("<9i", tm)
            # the largest angle between corresponding rows (each row an axis, 8.8)
            worst = 0.0
            for r in range(3):
                ra, rb = a[3 * r:3 * r + 3], b[3 * r:3 * r + 3]
                na = math.sqrt(sum(x * x for x in ra)) or 1.0
                nb = math.sqrt(sum(x * x for x in rb)) or 1.0
                c = sum(x * y for x, y in zip(ra, rb)) / (na * nb)
                worst = max(worst, math.degrees(math.acos(max(-1.0, min(1.0, c)))))
            drift.append(worst)
            sc.ex("SM %X:%X %s" % (ds, obj + 0x2C, " ".join("%02X" % c for c in pm)))
        prev = cur
        sc.ex("RUN")
        if fire:
            sc.key(0x39, hold)
        else:
            time.sleep(hold)
        cycles += 1
        if cycles % 20 == 0:
            print("%6.1f s: cycle %d, target hits %s%s" % (
                time.time() - t0, cycles, hits,
                ", target nose off the player's by %.0f deg at the copy (first: %.0f)" % (drift[-1], drift[0]) if drift else ""),
                flush=True)
    sc.stop_v86()
    f1 = sc.frame_counter(delta)
    sc.ex("BPDEL *")
    sc.ex("SM %X:%X %02X" % (ds, MIDAIR, midair))
    sc.ex("RUN")
    print("%s after %d cycles, %.1f s, %d frames; hits on the target by partner vtable: %s (total %d)" % (
        result, cycles, time.time() - t0, (f1 - f0) & 0xFFFF, {"%04X" % k: c for k, c in hits.items()},
        sum(hits.values())), flush=True)
    print("gun hits by zone: %s" % {ZONES[z] if z < len(ZONES) else z: c for z, c in sorted(zones.items())}, flush=True)


if __name__ == "__main__":
    main()
