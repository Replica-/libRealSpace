"""Hold the original's player at a fixed point and log every aircraft hit (the remake's campaign_check SC_HOLD_NAV
counterpart, MISN-15A's ace comparison). Combines hold_track.py (every PERIOD seconds the player's object is put
back at HOLD) and hit_watch.py (breakpoints on the hit / kill handler stubs, load + 6B45h / 6B42h, IP 0020h; the
hit aircraft's DS pointer is the stub's arg_4, the partner (round, missile, terrain) arg_6 with its vtable).

    python -I hold_hits.py SECONDS PERIOD HOLD_X HOLD_UP HOLD_Z [OUT]      (remake axes: x, up, z)
"""
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402

IP = 0x0020


def w(seg, off):
    return struct.unpack("<H", sc.mem("%X:%X" % (seg, off & 0xFFFF), 2))[0]


def main():
    secs, period = float(sys.argv[1]), float(sys.argv[2])
    hx, hup, hz = (float(a) for a in sys.argv[3:6])
    out = open(sys.argv[6], "w") if len(sys.argv) > 6 else None

    def log(s):
        print(s, flush=True)
        if out:
            out.write(s + "\n")
            out.flush()

    sc.stop_v86()
    load = sc.strike_load()
    delta = sc.data_delta()
    ds = load + 0x6C4C
    stubs = {load + 0x6B45: "hit", load + 0x6B42: "kill"}
    hold = struct.pack("<iii", int(hx * 256), int(-hz * 256), int(hup * 256))

    def arm():
        sc.ex("BPDEL *")
        for cs in stubs:
            sc.ex("BP %04X:%04X" % (cs, IP))
        sc.ex("RUN")

    def put_back():
        player = w(ds, 0x5092)
        sc.ex("SM %X:%X %s" % (ds, player + 0x12, " ".join("%02X" % c for c in hold)))
        return player

    put_back()
    arm()
    t0 = time.time()
    next_hold = t0 + period
    hits = 0
    while time.time() - t0 < secs:
        time.sleep(0.25)
        r = sc.regs("CS EIP")
        time.sleep(0.03)
        if r == sc.regs("CS EIP") and r[0] in stubs and (r[1] & 0xFFFF) == IP:
            ss, sp = sc.regs("SS ESP")
            st = sc.mem("%X:%X" % (ss, sp & 0xFFFF), 0x10)
            ret_ip, ret_cs, obj_off, obj_seg, a4, a6, a8 = struct.unpack_from("<HHHHHHI", st, 0)
            player = w(ds, 0x5092)
            frame = sc.frame_counter(delta)
            who = "PLAYER" if a4 == player else "%04X" % a4
            if stubs[r[0]] == "hit" and a4 == player:
                hits += 1
            log("%6.1f s frame %d %s %s partner %04X vt %04X" % (time.time() - t0, frame, stubs[r[0]], who, a6,
                                                                  w(ds, a6)))
            # run to the caller's return point first (the overlay manager re-enters the stub), then re-arm
            sc.ex("BPDEL *")
            sc.ex("BP %04X:%04X" % (ret_cs, ret_ip))
            sc.ex("RUN")
            t1 = time.time()
            while time.time() - t1 < 10:
                time.sleep(0.1)
                q = sc.regs("CS EIP")
                if q[0] == ret_cs and (q[1] & 0xFFFF) == ret_ip and q == sc.regs("CS EIP"):
                    break
            arm()
        if time.time() >= next_hold:
            next_hold += period
            sc.stop_v86()
            put_back()
            sc.ex("RUN")
    sc.stop_v86()
    sc.ex("BPDEL *")
    sc.ex("RUN")
    log("player hits: %d in %.0f s" % (hits, secs))


if __name__ == "__main__":
    main()
