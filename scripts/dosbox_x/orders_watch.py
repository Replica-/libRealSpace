"""Give a wingman radio orders in the running original and log how its pilot state answers (GAPS item 11).

Finds the wingman's pilot block with one break at the follow-order handler 1911:0005 (live CS = load + 0911h; the
pilot is the far pointer at [sp+4] on entry), then, while running, sends the key sequences given on the command
line and samples twice a second: the frame, the pilot's order +10Ah, its argument +10Ch, follow state +136h, air
sub-state +14Dh, target +1F0h, leader +132h, and the wingman's distance / height / bearing from the player.

    python -I orders_watch.py SECONDS OUT  T1:KEYS  T2:KEYS ...
KEYS is a comma list of set-1 scan codes in hex sent 0.4 s apart, at T seconds after the watch starts, e.g.
"5:2E,02,04" = C, 1, 3 (open the radio, pick the first wingman, pick line 3); "18:50*2.0" holds a key 2 s.
"""
import math
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402


def i32(b, o):
    return struct.unpack_from("<i", b, o)[0]


def main():
    secs = float(sys.argv[1])
    out = open(sys.argv[2], "w")
    plan = []
    for arg in sys.argv[3:]:
        t, keys = arg.split(":")
        steps = []
        for k in keys.split(","):
            code, _, hold = k.partition("*")
            steps.append((int(code, 16), float(hold) if hold else 0.15))
        plan.append((float(t), steps))
    plan.sort()

    def log(s):
        print(s, flush=True)
        out.write(s + "\n")
        out.flush()

    while True:  # wait for the first flight frame (poll no faster than every 5 s while the game loads)
        try:
            sc.stop_v86()
            delta = sc.data_delta()
            if delta is not None and delta > 0 and sc.frame_counter(delta) > 0:
                break
        except Exception:
            pass
        try:
            sc.ex("RUN")
        except Exception:
            pass
        time.sleep(5)
    log("flight started")
    load = sc.strike_load()
    ds = load + 0x6C4C
    cs = load + 0x0911
    pilot = None

    def find_pilot(wait):
        """One short try: break at the follow-order handler for up to WAIT seconds."""
        sc.stop_v86()
        sc.ex("BPDEL *")
        sc.ex("BP %04X:0005" % cs)
        sc.ex("RUN")
        found = None
        t1 = time.time()
        while found is None and time.time() - t1 < wait:
            time.sleep(0.05)
            r = sc.regs("CS EIP")
            if r[0] != cs or (r[1] & 0xFFFF) != 5 or r != sc.regs("CS EIP"):
                continue
            ss, sp = sc.regs("SS ESP")
            off, seg = struct.unpack("<2H", sc.mem("%X:%X" % (ss, (sp & 0xFFFF) + 4), 4))
            found = (seg, off)
        sc.ex("BPDEL *")
        sc.ex("RUN")
        return found

    t0 = time.time()
    last = None
    while time.time() - t0 < secs:
        now = time.time() - t0
        while plan and plan[0][0] <= now:
            _, keys = plan.pop(0)
            for k, hold in keys:
                sc.key(k, hold)
                time.sleep(0.4)
            log("%6.1f keys %s" % (time.time() - t0, ",".join("%02X" % k for k, _ in keys)))
        if pilot is None:
            pilot = find_pilot(1.5)
            if pilot is None:
                time.sleep(0.5)
                continue
            log("%6.1f pilot %04X:%04X" % ((time.time() - t0,) + pilot))
        sc.stop_v86()
        p = sc.mem("%X:%X" % pilot, 0x200)
        frame = sc.frame_counter(delta)
        player = struct.unpack("<H", sc.mem("%X:5092" % ds, 2))[0]
        pobj = sc.mem("%X:%X" % (ds, player), 0x20)
        wobj_off = struct.unpack_from("<H", p, 0xD2)[0]
        wobj = sc.mem("%X:%X" % (ds, wobj_off), 0x20)
        sc.ex("RUN")
        dx = (i32(wobj, 0x12) - i32(pobj, 0x12)) / 256.0
        dy = (i32(wobj, 0x16) - i32(pobj, 0x16)) / 256.0
        dz = (i32(wobj, 0x1A) - i32(pobj, 0x1A)) / 256.0
        order, arg = struct.unpack_from("<HH", p, 0x10A)
        state = (order, arg, p[0x136], p[0x14D], struct.unpack_from("<H", p, 0x1F0)[0],
                 struct.unpack_from("<H", p, 0x132)[0])
        line = ("%6.1f f=%d order=%X arg=%X st136=%d st14D=%d tgt=%X lead=%X d=%.0f dz=%.0f brg=%.0f" %
                ((now, frame) + state + (math.hypot(dx, dy), dz, math.degrees(math.atan2(dx, dy)))))
        if state != last or int(now) % 5 == 0:
            log(line)
        last = state
        time.sleep(0.5)
    out.close()


if __name__ == "__main__":
    main()
