"""Watch the original's fly-by whoosh test (GOG 67d1:0429, called every 4th frame from 67d1:06b9) during
MISN-1A's first autopilot. Start the game first (start.py MISN-1A); this script flies (throttle, pull up, gear,
autopilot at +40 s) and logs, from 1 s before the autopilot for WINDOW seconds:
  view   - the aircraft the current view is attached to ([view+50h] method +1Ch), per test
  whoosh - each time the test fires: which aircraft, and code 1 (line of sight turns > 80 deg/s) or 2 (30..80)
Objects are DS near pointers; the player's is the word at DS:5092.

    python -I whoosh_watch.py [WINDOW]
"""
import collections
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402

FUNC = 0x0429             # Ghidra 67d1:0429, image segment 57D1
AFTER_ATTACH = FUNC + 0x5D   # pop cx after lcall [bx+1Ch]: AX = attached aircraft, SI = candidate, DI = view
CODE1 = FUNC + 0x1A3
CODE2 = FUNC + 0x1A7


def frame(delta):
    return sc.frame_counter(delta)


def main():
    window = float(sys.argv[1]) if len(sys.argv) > 1 else 20.0
    while True:
        try:
            sc.stop_v86()
            delta = sc.data_delta()
            if delta is not None and frame(delta) > 0:
                break
        except Exception:
            pass
        try:
            sc.ex("RUN")
        except Exception:
            pass
        time.sleep(1)
    load = sc.strike_load()
    ds = load + 0x6C4C
    cs = load + 0x57D1
    sc.ex("RUN")
    t0 = time.time()
    for at, code, hold in ((4, 0x0B, 0.15), (18, 0x50, 2.0), (23, 0x26, 0.15)):
        while time.time() - t0 < at:
            time.sleep(0.2)
        sc.key(code, hold)
    while time.time() - t0 < 39:
        time.sleep(0.2)
    sc.stop_v86()
    player = int.from_bytes(sc.mem("%X:%X" % (ds, 0x5092), 2), "little")
    print("player object DS:%04X" % player, flush=True)
    for ip in (AFTER_ATTACH, CODE1, CODE2):
        sc.ex("BP %04X:%04X" % (cs, ip))
    sc.ex("RUN")
    sc.key(0x1E)  # A: autopilot
    attached = collections.Counter()
    t1 = time.time()
    presses = [t1 + 12, t1 + 24]  # A again after each jump (the next nav points)
    while time.time() - t1 < window:
        if presses and time.time() >= presses[0]:
            presses.pop(0)
            sc.stop_v86()
            print("frame %d: A again" % frame(sc.data_delta()), flush=True)
            sc.ex("RUN")
            sc.key(0x1E)
        time.sleep(0.1)
        r = sc.ex("EV CS EIP")[-1].split()
        time.sleep(0.05)
        if r != sc.ex("EV CS EIP")[-1].split() or int(r[0], 16) != cs:
            continue
        ip = int(r[1], 16) & 0xFFFF
        ax, si, di = (v & 0xFFFF for v in sc.regs("EAX ESI EDI"))
        f = frame(sc.data_delta())
        if ip == AFTER_ATTACH:
            key = ("view %04X attached %04X%s" % (di, ax, " (player)" if ax == player else ""))
            if key not in attached:
                print("frame %d %s, candidate %04X%s" % (f, key, si, " (player)" if si == player else ""), flush=True)
            attached[key] += 1
        elif ip in (CODE1, CODE2):
            print("frame %d WHOOSH code %d by %04X%s" % (f, 1 if ip == CODE1 else 2, si,
                                                          " (player)" if si == player else ""), flush=True)
        sc.ex("RUN")
    sc.stop_v86()
    sc.ex("BPDEL *")
    sc.ex("RUN")
    print("attachment counts:", dict(attached))


if __name__ == "__main__":
    main()
