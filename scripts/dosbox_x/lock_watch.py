"""Watch the AI attack tick's missile branch and its station lock in the running original (GAPS 2b).

GOG 167c:0a8a is the attack tick (attack object far at [bp+6]; +0Dh pilot, +20h target near, +1Eh ammo). Breaks at
  0B5D  the station accepted the weapon (3922:28c4 = 4922:28c4 returned non-zero)
  0BB4  missile branch with ammo > 0 (next: lock == target ?)
  0C3C  lock != target: the attack sets the request controls +21h = 1
  0C0D  4922:10fe returned non-zero: launch
live CS = load + 067Ch. Per stop it logs the frame, the pilot, the station (pilot +D4h) lock +0Dh, mode +13h,
range +3Eh, cone +42h, the controls (pilot +07h) +21h / +22h, the target, and for owner / lock / target the side
(+50h) and distance from the owner (object +12h, int32 24.8).

    python -I lock_watch.py SECONDS [OUT]
"""
import math
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402

IPS = {0x0B5D: "accept", 0x0BB4: "missile", 0x0C3C: "request", 0x0C0D: "LAUNCH"}


def obj_info(ds, near):
    if not near:
        return None
    b = sc.mem("%X:%X" % (ds, near), 0x60)
    x, y, z = struct.unpack_from("<iii", b, 0x12)
    return b[0x50], (x / 256.0, y / 256.0, z / 256.0)


def arm(cs):
    for ip in IPS:
        sc.ex("BP %04X:%04X" % (cs, ip))
    sc.ex("RUN")


def main():
    secs = float(sys.argv[1])
    out = open(sys.argv[2], "w") if len(sys.argv) > 2 else None
    sc.stop_v86()
    load = sc.strike_load()
    delta = sc.data_delta()
    cs = load + 0x067C
    ds = load + 0x6C4C
    sc.ex("BPDEL *")
    arm(cs)
    t0 = time.time()
    while time.time() - t0 < secs:
        time.sleep(0.05)
        r = sc.regs("CS EIP")
        ip = r[1] & 0xFFFF
        if r[0] != cs or ip not in IPS or r != sc.regs("CS EIP"):
            continue
        ss, bp = sc.regs("SS EBP")
        a_off, a_seg = struct.unpack("<HH", sc.mem("%X:%X" % (ss, (bp & 0xFFFF) + 6), 4))
        att = sc.mem("%X:%X" % (a_seg, a_off), 0x24)
        p_off, p_seg = struct.unpack_from("<HH", att, 0x0D)
        target = struct.unpack_from("<H", att, 0x20)[0]
        pil = sc.mem("%X:%X" % (p_seg, p_off), 0xE0)
        c_off, c_seg = struct.unpack_from("<HH", pil, 0x07)
        s_off, s_seg = struct.unpack_from("<HH", pil, 0xD4)
        ctl = sc.mem("%X:%X" % (c_seg, c_off), 0x24)
        st = sc.mem("%X:%X" % (s_seg, s_off), 0x44)
        owner = struct.unpack_from("<H", st, 0x09)[0]
        lock = struct.unpack_from("<H", st, 0x0D)[0]
        o = obj_info(ds, owner)
        parts = []
        for name, near in (("lock", lock), ("tgt", target)):
            i = obj_info(ds, near)
            if i is None:
                parts.append("%s=0" % name)
            else:
                d = math.dist(i[1], o[1]) if o else -1
                parts.append("%s=%04X side %d d %.0f" % (name, near, i[0], d))
        line = "frame %d %-7s pilot %04X:%04X owner %04X side %s mode %d range %d cone %d req %d/%d ammo %d %s" % (
            sc.frame_counter(delta), IPS[ip], p_seg, p_off, owner, o[0] if o else "?", st[0x13],
            struct.unpack_from("<i", st, 0x3E)[0], struct.unpack_from("<h", st, 0x42)[0], ctl[0x21], ctl[0x22],
            struct.unpack_from("<h", att, 0x1E)[0], " ".join(parts))
        print(line, flush=True)
        if out:
            out.write(line + "\n")
            out.flush()
        sc.ex("BPDEL *")
        sc.ex("RUN")
        time.sleep(0.03)
        sc.stop_v86()
        arm(cs)
    sc.stop_v86()
    sc.ex("BPDEL *")
    sc.ex("RUN")


if __name__ == "__main__":
    main()
