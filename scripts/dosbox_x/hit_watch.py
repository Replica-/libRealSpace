"""Log every aircraft hit in the running original (GOG): the aircraft hit handler is overlay ovr089 (listing
sub_9D910, file A61B0), one far entry. Every call goes far to its stub in the main image (image 6B450, entry at
+20h), which does not move, so the breakpoint sits there: live CS = load + 6B45h, IP 0020.

At the stub entry the stack holds the far return address, then the handler's arguments: arg_0 far pointer to the
hit aircraft's object (its +36h is the near pilot/flight object), arg_4 the hit object's DS pointer (the player is
DS:A63E, see objects.py), arg_6 the partner's DS pointer (round, missile or terrain; its first word is its vtable),
arg_8 dword. A terrain crash of the player fires it (checked), so silence means no hits. The kill handler ovr088
(sub_9D770, stub image 6B420) is watched too. The 'flight' column is not decoded.

With --fly it first flies MISN-1A to the MiG fight (misn1a_combat.STEPS), hands off afterwards.

    python -I hit_watch.py [--fly] [SECONDS] [OUT.tsv]
"""
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402
import misn1a_combat  # noqa: E402


def w(seg, off):
    return struct.unpack("<H", sc.mem("%X:%X" % (seg, off & 0xFFFF), 2))[0]


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    if "--fly" in sys.argv:
        misn1a_combat.main()
    secs = float(args[0]) if args else 180
    out = args[1] if len(args) > 1 else None
    sc.stop_v86()
    load = sc.strike_load()
    delta = sc.data_delta()
    ds = load + 0x6C4C
    ip = 0x0020
    stubs = {load + 0x6B45: "hit", load + 0x6B42: "kill"}  # ovr089 damage, ovr088 kill handler (sub_9D770)
    sc.ex("BPDEL *")
    for cs in stubs:
        print(stubs[cs], "stub", sc.mem("%X:0" % cs, 0x28).hex(), flush=True)
        sc.ex("BP %04X:%04X" % (cs, ip))
    sc.ex("RUN")
    head = "what\tframe\tobj\tobj36\tflight\targ4\targ4_55\tsi\tsi_vt\targ8\tcaller"
    print(head, flush=True)
    rows = []
    t0 = time.time()
    while time.time() - t0 < secs:
        time.sleep(0.25)
        r = sc.regs("CS EIP")
        time.sleep(0.03)
        if r != sc.regs("CS EIP") or r[0] not in stubs or (r[1] & 0xFFFF) != ip:
            continue
        what = stubs[r[0]]
        ss, sp = sc.regs("SS ESP")
        st = sc.mem("%X:%X" % (ss, sp & 0xFFFF), 0x10)
        ret_ip, ret_cs, obj_off, obj_seg, a4, a6, a8 = struct.unpack_from("<HHHHHHI", st, 0)
        obj36 = w(obj_seg, obj_off + 0x36)
        # GOG calls the pilot object's [vtable+44h] to get the flight block; read the flight pointer the
        # remake's notes give for the player (DS:A0EC) by comparing the near object instead
        flight = w(ds, obj36 + 2)
        a4_55 = struct.unpack("<I", sc.mem("%X:%X" % (ds, a4 + 0x55), 4))[0]
        vt = w(ds, a6)
        a4_55 = (a4_55 & 0xFFFF0000) | w(ds, a4)  # low word: the hit object's vtable (25F6 = plane)
        f = sc.frame_counter(delta)
        row = what + "\t%d\t%04X:%04X\t%04X\t%04X\t%04X\t%08X\t%04X\t%04X\t%08X\t%04X:%04X" % (
            f, obj_seg, obj_off, obj36, flight, a4, a4_55, a6, vt, a8, ret_cs - load + 0x1000, ret_ip)
        print(row, flush=True)
        rows.append(row)
        # the overlay manager re-runs the stub entry once the overlay is in, which would stop here again for the
        # same call: run to the caller's return point first, then re-arm the stubs
        sc.ex("BPDEL *")
        sc.ex("BP %04X:%04X" % (ret_cs, ret_ip))
        sc.ex("RUN")
        t1 = time.time()
        while time.time() - t1 < 10:
            time.sleep(0.1)
            r = sc.regs("CS EIP")
            if r[0] == ret_cs and (r[1] & 0xFFFF) == ret_ip and r == sc.regs("CS EIP"):
                break
        sc.ex("BPDEL *")
        for cs in stubs:
            sc.ex("BP %04X:%04X" % (cs, ip))
        sc.ex("RUN")
    sc.stop_v86()
    sc.ex("BPDEL *")
    sc.ex("RUN")
    if out:
        with open(out, "w") as fh:
            fh.write(head + "\n" + "\n".join(rows) + "\n")


if __name__ == "__main__":
    main()
