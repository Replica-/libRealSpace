"""Watch the original's level-dependent AI choices (GOG build, doc/decomp/GOG_BUILD.md "The level tables").

Breaks at:
  167c:06bd / 167c:07e8  pursuit start / think storing the speed demand (AX -> DS:4E85)
  167c:0d3f              missile window refused: target beyond 2800 ft and the shooter at level 2
  167c:0d42              missile window past the 2800 ft test
  1521:0b05              missile evasion entry
and records the attack object's plane (+0Dh) level (+B0h), bearing (DS:4E2D), distance (DS:4E33), target speed
(DS:4E37) and own speed (DS:4E83). Start the game and fly to the fight first (misn1a_combat.py).

    python -I level_watch.py SECONDS [out.tsv]
"""
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402

SITES = {
    (0x67C, 0x06BD): "pursuit_start",
    (0x67C, 0x07E8): "pursuit_think",
    (0x67C, 0x0D3F): "missile_refused_ace",
    (0x67C, 0x0D42): "missile_dist_ok",
    (0x521, 0x0B05): "evasion",
}


def main():
    secs = float(sys.argv[1])
    out = open(sys.argv[2], "w") if len(sys.argv) > 2 else None
    sc.stop_v86()
    load = sc.strike_load()
    ds = load + 0x6C4C
    delta = sc.data_delta()
    sites = {(load + seg, off): name for (seg, off), name in SITES.items()}
    sc.ex("BPDEL *")
    for cs, ip in sites:
        sc.ex("BP %04X:%04X" % (cs, ip))
    header = "frame\tsite\tAX\tlevel\tbearing\tdistance\ttarget_speed\town_speed"
    print(header, flush=True)
    if out:
        out.write(header + "\n")
    sc.ex("RUN")
    t0 = time.time()
    last = None
    while time.time() - t0 < secs:
        time.sleep(0.15)
        r = sc.regs("CS EIP")
        time.sleep(0.05)
        if r != sc.regs("CS EIP"):
            continue  # still running
        key = (r[0], r[1] & 0xFFFF)
        if key not in sites:
            continue
        ax, bp = sc.regs("EAX EBP")
        name = sites[key]
        level = -1
        if name != "evasion":
            aoff, aseg = struct.unpack("<HH", sc.mem("%X:%X" % (sc.regs("SS")[0], (bp & 0xFFFF) + 6), 4))
            poff, pseg = struct.unpack_from("<HH", sc.mem("%X:%X" % (aseg, aoff), 0x24), 0xD)
            level = sc.mem("%X:%X" % (pseg, poff + 0xB0), 1)[0]
        dsv = sc.mem("%X:4E2D" % ds, 0x5A)
        bearing = struct.unpack_from("<h", dsv, 0)[0]
        distance = struct.unpack_from("<i", dsv, 0x4E33 - 0x4E2D)[0]
        target_speed = struct.unpack_from("<h", dsv, 0x4E37 - 0x4E2D)[0]
        own_speed = struct.unpack_from("<h", dsv, 0x4E83 - 0x4E2D)[0]
        frame = sc.frame_counter(delta)
        row = "%d\t%s\t%d\t%d\t%d\t%d\t%d\t%d" % (frame, name, ax & 0xFFFF, level, bearing, distance,
                                                  target_speed, own_speed)
        if row != last:
            print(row, flush=True)
            if out:
                out.write(row + "\n")
            last = row
        sc.ex("RUN")
    sc.stop_v86()
    sc.ex("BPDEL *")
    sc.ex("RUN")
    if out:
        out.close()


if __name__ == "__main__":
    main()
