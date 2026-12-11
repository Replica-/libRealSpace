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

    python -I tu20_hits.py SECONDS DS_OBJ [AHEAD_M] [HOLD_S] [--nofire]      (DS_OBJ in hex, from objects.py)
"""
import math
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402

PLANE_VT = 0x25F6
IP = 0x0020
MIDAIR = 0x5104
ZONES = ["COCKPIT", "FUSELAGE", "LWING", "RWING", "ELEVATOR", "TAIL", "BIGSPHER"]


def w(seg, off):
    return struct.unpack("<H", sc.mem("%X:%X" % (seg, off & 0xFFFF), 2))[0]


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    fire = "--nofire" not in sys.argv
    secs = float(args[0])
    obj = int(args[1], 16)
    ahead = float(args[2]) if len(args) > 2 else 300.0
    hold = float(args[3]) if len(args) > 3 else 0.3
    sc.stop_v86()
    load = sc.strike_load()
    delta = sc.data_delta()
    ds = load + 0x6C4C
    stubs = {load + 0x6B45: "hit", load + 0x6B42: "kill"}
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

    def take_call(what):
        """Log the handler call the game is stopped at, run to its return point, re-arm. True if it is the
        target's kill."""
        ss, sp = sc.regs("SS ESP")
        st = sc.mem("%X:%X" % (ss, sp & 0xFFFF), 0x10)
        ret_ip, ret_cs, obj_off, obj_seg, a4, a6, a8 = struct.unpack_from("<HHHHHHI", st, 0)
        vt = w(ds, a6)
        f = sc.frame_counter(delta)
        mine = a4 == obj
        zone = a8 & 0xFF
        print("%s frame %d hit object %04X partner %04X vtable %04X arg8 %08X %s%s" % (
            what, f, a4, a6, vt, a8, ZONES[zone] if what == "hit" and zone < len(ZONES) else "",
            "  <- target" if mine else ""), flush=True)
        sc.ex("BPDEL *")
        sc.ex("BP %04X:%04X" % (ret_cs, ret_ip))
        sc.ex("RUN")
        t1 = time.time()
        while time.time() - t1 < 10:
            time.sleep(0.1)
            r = sc.regs("CS EIP")
            if r[0] == ret_cs and (r[1] & 0xFFFF) == ret_ip and r == sc.regs("CS EIP"):
                break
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
        prev = cur
        sc.ex("RUN")
        if fire:
            sc.key(0x39, hold)
        else:
            time.sleep(hold)
        cycles += 1
        if cycles % 20 == 0:
            print("%6.1f s: cycle %d, target hits %s" % (time.time() - t0, cycles, hits), flush=True)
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
