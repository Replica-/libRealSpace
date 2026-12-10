"""Log the AI radio calls in the running original (GOG 1911:129a(pilot far, to, code, forced), GOG_AI_BEHAVIOURS.md
2.7). Breaks at the entry, live CS = load + 0911h, and prints the frame, the pilot, its side, the code, the forced
flag, and the pilot's +F4h (time of the last call 6), +136h, +10Ah (order) and +1EAh (reaction state).

    python -I radio_watch.py SECONDS [OUT]
"""
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402

ENTRY = 0x129A


def main():
    secs = float(sys.argv[1])
    out = open(sys.argv[2], "w") if len(sys.argv) > 2 else None
    sc.stop_v86()
    load = sc.strike_load()
    delta = sc.data_delta()
    cs = load + 0x0911
    ds = load + 0x6C4C
    sc.ex("BPDEL *")
    sc.ex("BP %04X:%04X" % (cs, ENTRY))
    sc.ex("RUN")
    t0 = time.time()
    while time.time() - t0 < secs:
        time.sleep(0.05)
        r = sc.regs("CS EIP")
        if r[0] != cs or (r[1] & 0xFFFF) != ENTRY or r != sc.regs("CS EIP"):
            continue
        ss, sp = sc.regs("SS ESP")
        args = sc.mem("%X:%X" % (ss, sp & 0xFFFF), 12)
        _, _, p_off, p_seg, to, code = struct.unpack_from("<6H", args, 0)
        forced = sc.mem("%X:%X" % (ss, (sp & 0xFFFF) + 12), 2)[0]
        pil = sc.mem("%X:%X" % (p_seg, p_off), 0x200)
        wobj = struct.unpack_from("<H", pil, 0xD2)[0]
        side = sc.mem("%X:%X" % (ds, wobj + 0x50), 1)[0] if wobj else -1
        line = "frame %d pilot %04X:%04X obj %04X side %d code %02X to %04X forced %d clock %d F4 %d 136 %d order %04X 1EA %d mute %d" % (
            sc.frame_counter(delta), p_seg, p_off, wobj, side, code & 0xFF, to, forced,
            struct.unpack_from("<i", pil, 0xE0)[0] >> 8, struct.unpack_from("<i", pil, 0xF4)[0], pil[0x136],
            struct.unpack_from("<H", pil, 0x10A)[0], pil[0x1EA], pil[0x163])
        print(line, flush=True)
        if out:
            out.write(line + "\n")
            out.flush()
        sc.ex("BPDEL *")
        sc.ex("RUN")
        time.sleep(0.03)
        sc.stop_v86()
        sc.ex("BP %04X:%04X" % (cs, ENTRY))
        sc.ex("RUN")
    sc.stop_v86()
    sc.ex("BPDEL *")
    sc.ex("RUN")


if __name__ == "__main__":
    main()
