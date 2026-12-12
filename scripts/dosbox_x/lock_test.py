"""Put an aircraft's damage record into the locked state the remake reached in MISN-5A (GAPS 15) and read it back.

GOG's damage routine (ovr079, file A5290) takes a far pointer to a 47h-byte record: max[23] at +0, dmg[23] at +17h,
zone[23] at +2Eh, the aircraft's DS object at +45h. Each hit fills the zone's candidate systems round-robin from a
random position k, each step sized from the room max[k] - dmg[k] of GLOBAL slot k (file A5290 +9Ah), so once the
slots at the candidates' positions are full no later hit adds anything. The record is found by scanning conventional
memory for the object pointer at +45h with zone bytes 0..6 before it. That scan does not find GOG's records: they
sit above 640 KB (a TU-20's at B122:0004 in MISN-5A). lock5a.py logs the record from the damage call itself
(bplog.py) and writes the lock there; this file keeps SLOTS / LOCKED_FULL for it.

    python -I lock_test.py DS_OBJ find      print the record (address, max, dmg, zone per slot)
    python -I lock_test.py DS_OBJ lock      write the locked dmg[] (the remake's TU-20#7 after its 7th hit)
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402

SLOTS = ["ENGINE", "FUEL", "RUDDER", "ELEVATOR", "AILERON", "LWING", "RWING", "LANDGEAR", "FLAPS", "BRAKES",
         "HYDRLIC", "GUN", "RADAR", "RADIO", "PLAYER", "HARDPT1", "HARDPT2", "HARDPT3", "HARDPT4", "HARDPT5",
         "HARDPT6", "HARDPT7", "HARDPT8"]
# remake MISN-5A, TU-20#7 after its 7th hit: these systems destroyed (dmg = max), the rest untouched
LOCKED_FULL = {"ENGINE", "FUEL", "AILERON", "LANDGEAR", "BRAKES", "GUN", "RADAR", "HARDPT2", "HARDPT4", "HARDPT6",
               "HARDPT7", "HARDPT8"}


def find(obj):
    low = sc.mem("0:0", 0xA0000)
    hits = []
    needle = struct.pack("<H", obj)
    start = 0
    while True:
        p = low.find(needle, start)
        if p < 0:
            break
        start = p + 1
        base = p - 0x45
        if base < 0:
            continue
        mx, dmg, zone = low[base:base + 23], low[base + 0x17:base + 0x2E], low[base + 0x2E:base + 0x45]
        if all(z <= 6 for z in zone) and 60 <= sum(mx) <= 400 and all(d <= m for d, m in zip(dmg, mx)):
            hits.append((base, mx, dmg, zone))
    return hits


def show(base, mx, dmg, zone):
    print("record at linear %05X (%04X:%04X)" % (base, base >> 4, base & 15))
    for i, name in enumerate(SLOTS):
        print("   %2d %-8s max %3d dmg %3d zone %d" % (i, name, mx[i], dmg[i], zone[i]))
    print("   damage %d of %d (%d%%)" % (sum(dmg), sum(mx), 100 * sum(dmg) // max(1, sum(mx))))


def main():
    obj, what = int(sys.argv[1], 16), sys.argv[2]
    sc.stop_v86()
    try:
        recs = find(obj)
        if len(recs) != 1:
            print("found %d candidate records" % len(recs))
            for r in recs:
                show(*r)
            return
        base, mx, dmg, zone = recs[0]
        if what == "lock":
            for i, name in enumerate(SLOTS):
                want = mx[i] if name in LOCKED_FULL else 0
                sc.ex("SM %X:%X %02X" % ((base + 0x17 + i) >> 4, (base + 0x17 + i) & 15, want))
            base, mx, dmg, zone = find(obj)[0]
        show(base, mx, dmg, zone)
    finally:
        sc.ex("RUN")


if __name__ == "__main__":
    main()
