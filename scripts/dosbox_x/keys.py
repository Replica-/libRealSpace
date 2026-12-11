"""Send timed keys to the running original without stopping it (safe while it loads overlays, e.g. during the
autopilot fly-by; stopping the emulation then can end in "Runtime overlay error").

    python -I keys.py [--wait-flight] T:KEYS [T:KEYS ...]
T is seconds from now; KEYS a comma list of set-1 scan codes in hex, "50*2.0" holds a key 2 s.
"""
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402


def wait_flight():
    """Poll (every 5 s, no faster while the game loads) until the first flight frame."""
    while True:
        try:
            sc.stop_v86()
            d = sc.data_delta()
            ok = d is not None and d > 0 and sc.frame_counter(d) > 0
        except Exception:
            ok = False
        try:
            sc.ex("RUN")
        except Exception:
            pass
        if ok:
            return
        time.sleep(5)


def main():
    args = sys.argv[1:]
    if args and args[0] == "--wait-flight":
        args = args[1:]
        wait_flight()
        print("flight started", flush=True)
    plan = []
    for arg in args:
        t, keys = arg.split(":")
        plan.append((float(t), [k for k in keys.split(",") if k]))  # "T:" only waits until T
    plan.sort()
    t0 = time.time()
    for at, keys in plan:
        while time.time() - t0 < at:
            time.sleep(0.1)
        for k in keys:
            code, _, hold = k.partition("*")
            sc.key(int(code, 16), float(hold) if hold else 0.15)
            time.sleep(0.4)
        print("%6.1f keys %s" % (time.time() - t0, ",".join(keys)), flush=True)


if __name__ == "__main__":
    main()
