"""Log the steering targets GOG's AI behaviours hand to the stick controller, in the running original.

Breaks at the controller's entry 13fc:031c (live CS = load + 3FC, IP 031C), about twice a second, and prints for
the plane being steered (far pointer argument; its +0Bh is the flight block): the wanted direction DS:4E6B/6F/73
against the current one 4E77/7B/7F (int32, shown / 256), the wanted speed 4E85, the pitch 4E87 -> 4E89 and bank
4E8B -> 4E8D targets, the turn angle 4E8F, the flag 4EA1, and the plane's position (+12h of its object).
Each line names the plane by its object offset; DS:[5092h] is the player.

    python -I ai_targets.py SECONDS [OUT]
"""
import struct
import sys
import time

sys.path.insert(0, __import__("os").path.dirname(__import__("os").path.abspath(__file__)))
import sc  # noqa: E402


def main():
    secs = float(sys.argv[1])
    out = open(sys.argv[2], "w") if len(sys.argv) > 2 else None
    sc.stop_v86()
    load = sc.strike_load()
    delta = sc.data_delta()
    ds = load + 0x6C4C
    cs, ip = load + 0x03FC, 0x031C
    sc.ex("BPDEL *")
    t0 = time.time()
    while time.time() - t0 < secs:
        sc.stop_v86()
        sc.ex("BP %04X:%04X" % (cs, ip))
        sc.ex("RUN")
        t1 = time.time()
        hit = False
        while time.time() - t1 < 3:
            time.sleep(0.05)
            r = sc.regs("CS EIP")
            if r[0] == cs and (r[1] & 0xFFFF) == ip and r == sc.regs("CS EIP"):
                hit = True
                break
        if hit:
            ss, sp = sc.regs("SS ESP")
            st = sc.mem("%X:%X" % (ss, sp & 0xFFFF), 8)
            p_off, p_seg = struct.unpack_from("<HH", st, 4)
            g = sc.mem("%X:4E6B" % ds, 0x38)
            i = lambda o: struct.unpack_from("<i", g, o - 0x4E6B)[0]
            h = lambda o: struct.unpack_from("<h", g, o - 0x4E6B)[0]
            obj = struct.unpack("<H", sc.mem("%X:%X" % (p_seg, (p_off + 0x0B) & 0xFFFF), 2))[0]
            player = struct.unpack("<H", sc.mem("%X:5092" % ds, 2))[0]
            f = sc.frame_counter(delta)
            line = ("frame %d plane %04X:%04X flight %04X%s want (%d %d %d) now (%d %d %d) speed %d "
                    "pitch %d->%d bank %d->%d turn %d 4EA1 %d") % (
                f, p_seg, p_off, obj, " PLAYER" if p_off == player else "",
                i(0x4E6B) >> 8, i(0x4E6F) >> 8, i(0x4E73) >> 8, i(0x4E77) >> 8, i(0x4E7B) >> 8, i(0x4E7F) >> 8,
                i(0x4E85) >> 8, i(0x4E87) >> 8, i(0x4E89) >> 8, i(0x4E8B) >> 8, i(0x4E8D) >> 8, i(0x4E8F) >> 8,
                g[0x4EA1 - 0x4E6B])
            print(line, flush=True)
            if out:
                out.write(line + "\n")
        sc.ex("BPDEL *")
        sc.ex("RUN")
        time.sleep(0.4)
    sc.stop_v86()
    sc.ex("BPDEL *")
    sc.ex("RUN")


if __name__ == "__main__":
    main()
