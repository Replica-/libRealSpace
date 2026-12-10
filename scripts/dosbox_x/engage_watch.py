"""Watch GOG's engage reaction and the follow order's air-engaged state in the running original
(GOG_AI_BEHAVIOURS.md 2.7 / 2.8). Breaks at 1b55:04cc (the engage reaction sets +1EAh = 1; pilot far at [bp+6]) and
1911:090e (the air-engaged state of order AAh; pilot far on the stack at entry), live CS = load + 0B55h / 0911h.
Logs the frame, which, the pilot's world object and side, hit flag +1F8h, order +10Ah, +136h, +14Dh, the clock and
+14Fh.

    python -I engage_watch.py SECONDS [OUT]
"""
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402


def main():
    secs = float(sys.argv[1])
    out = open(sys.argv[2], "w") if len(sys.argv) > 2 else None
    sc.stop_v86()
    load = sc.strike_load()
    delta = sc.data_delta()
    ds = load + 0x6C4C
    bps = {(load + 0x0B55, 0x04CC): "engaged", (load + 0x0911, 0x090E): "air-state"}

    def arm():
        for cs, ip in bps:
            sc.ex("BP %04X:%04X" % (cs, ip))
        sc.ex("RUN")

    sc.ex("BPDEL *")
    arm()
    t0 = time.time()
    while time.time() - t0 < secs:
        time.sleep(0.05)
        r = sc.regs("CS EIP")
        key = (r[0], r[1] & 0xFFFF)
        if key not in bps or r != sc.regs("CS EIP"):
            continue
        ss, sp, bp = sc.regs("SS ESP EBP")
        if bps[key] == "engaged":
            p_off, p_seg = struct.unpack("<HH", sc.mem("%X:%X" % (ss, (bp & 0xFFFF) + 6), 4))
        else:
            p_off, p_seg = struct.unpack("<HH", sc.mem("%X:%X" % (ss, (sp & 0xFFFF) + 4), 4))
        pil = sc.mem("%X:%X" % (p_seg, p_off), 0x200)
        wobj = struct.unpack_from("<H", pil, 0xD2)[0]
        side = sc.mem("%X:%X" % (ds, wobj + 0x50), 1)[0] if wobj else -1
        line = "frame %d %-9s obj %04X side %d hit %d order %04X 136 %d 14D %d clock %d 14F %d 1F0 %04X 132 %04X" % (
            sc.frame_counter(delta), bps[key], wobj, side, pil[0x1F8], struct.unpack_from("<H", pil, 0x10A)[0],
            pil[0x136], struct.unpack_from("<h", pil, 0x14D)[0], struct.unpack_from("<i", pil, 0xE0)[0] >> 8,
            struct.unpack_from("<i", pil, 0x14F)[0], struct.unpack_from("<H", pil, 0x1F0)[0],
            struct.unpack_from("<H", pil, 0x132)[0])
        print(line, flush=True)
        if out:
            out.write(line + "\n")
            out.flush()
        sc.ex("BPDEL *")
        sc.ex("RUN")
        time.sleep(0.03)
        sc.stop_v86()
        arm()
    sc.stop_v86()
    sc.ex("BPDEL *")
    sc.ex("RUN")


if __name__ == "__main__":
    main()
