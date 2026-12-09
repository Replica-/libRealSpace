"""Watch the original's AI attack objects (GOG 1724A, the gun/missile firing method) over time.

Every PERIOD seconds, breaks at the attack method for a few calls and records per attack object:
weapon flags (+14h, 800h = gun), timer (+16h, 24.8 s, starts at 4 s), gun frames fired so far (+13h),
missiles fired (+12h), ammo (+1Eh), the plane (+0Dh) and its pilot level (+B0h) / TH (+B2h) / AA (+B7h),
and the game's frame counter. Start the game and fly to the fight first (misn1a_combat.py).

    python -I attack_watch.py SECONDS [PERIOD] [out.tsv]
"""
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402


def main():
    secs = float(sys.argv[1])
    period = float(sys.argv[2]) if len(sys.argv) > 2 else 1.0
    out = open(sys.argv[3], "w") if len(sys.argv) > 3 else None
    sc.stop_v86()
    load = sc.strike_load()
    delta = sc.data_delta()
    cs, ip = load + 0x67C, 0x0A8A  # Ghidra 167c:0a8a
    sc.ex("BPDEL *")
    sc.ex("RUN")
    t0 = time.time()
    header = "frame\tobj\tflags\ttimer\tgun_frames\tmissiles\tammo\tplane\tlevel\tTH\tAA"
    print(header)
    if out:
        out.write(header + "\n")
    while time.time() - t0 < secs:
        time.sleep(period)
        sc.stop_v86()
        frame = sc.frame_counter(delta)
        sc.ex("BP %04X:%04X" % (cs, ip))
        sc.ex("RUN")
        seen = set()
        tries = 0
        while tries < 12:
            tries += 1
            time.sleep(0.12)
            r = sc.ex("EV CS EIP")[-1].split()
            time.sleep(0.08)
            if r != sc.ex("EV CS EIP")[-1].split() or (int(r[0], 16), int(r[1], 16)) != (cs, ip):
                continue
            ss, sp = sc.regs("SS ESP")
            _, _, aoff, aseg = struct.unpack("<4H", sc.mem("%X:%X" % (ss, sp & 0xFFFF), 8))
            if (aseg, aoff) in seen:
                break  # every attack object of this frame has been seen
            seen.add((aseg, aoff))
            obj = sc.mem("%X:%X" % (aseg, aoff), 0x24)
            poff, pseg = struct.unpack_from("<HH", obj, 0xD)
            plane = sc.mem("%X:%X" % (pseg, poff), 0xC0)
            row = "%d\t%04X:%04X\t%04X\t%.2f\t%d\t%d\t%d\t%04X:%04X\t%d\t%d\t%d" % (
                frame, aseg, aoff, struct.unpack_from("<H", obj, 0x14)[0],
                struct.unpack_from("<i", obj, 0x16)[0] / 256.0, obj[0x13], obj[0x12],
                struct.unpack_from("<h", obj, 0x1E)[0], pseg, poff, plane[0xB0], plane[0xB2], plane[0xB7])
            print(row, flush=True)
            if out:
                out.write(row + "\n")
            sc.ex("RUN")
        sc.stop_v86()
        sc.ex("BPDEL *")
        sc.ex("RUN")
    if out:
        out.close()


if __name__ == "__main__":
    main()
