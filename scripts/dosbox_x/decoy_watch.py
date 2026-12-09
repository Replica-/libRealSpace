"""Log the AI's decoy decisions in the running original (GOG 1521:0a02, doc/decomp/GOG_BUILD.md "Chaff and flares").

Breaks at 1521:0a86 (a chaff or flare was dropped: controls +24h / +25h set) and 1521:0a95 (the FL roll or the
decoy count refused), live CS = load + 521h, and prints the frame, which one, the pilot (far pointer at [bp+6]) and,
for a drop, whether it was chaff (+24h) or a flare (+25h).

    python -I decoy_watch.py SECONDS [OUT]
"""
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402

DROP, REFUSE = 0x0A86, 0x0A95


def main():
    secs = float(sys.argv[1])
    out = open(sys.argv[2], "w") if len(sys.argv) > 2 else None
    sc.stop_v86()
    load = sc.strike_load()
    delta = sc.data_delta()
    cs = load + 0x0521
    sc.ex("BPDEL *")
    sc.ex("BP %04X:%04X" % (cs, DROP))
    sc.ex("BP %04X:%04X" % (cs, REFUSE))
    sc.ex("RUN")
    t0 = time.time()
    drops = refusals = 0
    while time.time() - t0 < secs:
        time.sleep(0.05)
        r = sc.regs("CS EIP")
        ip = r[1] & 0xFFFF
        if r[0] != cs or ip not in (DROP, REFUSE) or r != sc.regs("CS EIP"):
            continue
        ss, bp = sc.regs("SS EBP")
        p_off, p_seg = struct.unpack("<HH", sc.mem("%X:%X" % (ss, (bp & 0xFFFF) + 6), 4))
        what = "refused"
        if ip == DROP:
            drops += 1
            c_off, c_seg = struct.unpack("<HH", sc.mem("%X:%X" % (p_seg, (p_off + 7) & 0xFFFF), 4))
            ctl = sc.mem("%X:%X" % (c_seg, (c_off + 0x24) & 0xFFFF), 2)
            what = "chaff" if ctl[0] else ("flare" if ctl[1] else "drop?")
        else:
            refusals += 1
        line = "frame %d pilot %04X:%04X %s" % (sc.frame_counter(delta), p_seg, p_off, what)
        print(line, flush=True)
        if out:
            out.write(line + "\n")
            out.flush()
        sc.ex("BPDEL *")
        sc.ex("RUN")
        time.sleep(0.03)
        sc.stop_v86()
        sc.ex("BP %04X:%04X" % (cs, DROP))
        sc.ex("BP %04X:%04X" % (cs, REFUSE))
        sc.ex("RUN")
    sc.stop_v86()
    sc.ex("BPDEL *")
    sc.ex("RUN")
    print("drops %d refusals %d" % (drops, refusals), flush=True)


if __name__ == "__main__":
    main()
