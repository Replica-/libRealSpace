"""Fly MISN-1A in the running original up to the MiG fight (start it with start.py MISN-1A first).

Same inputs as the run_original.ps1 script used for the AI comparison: full throttle, pull up,
gear up, autopilot twice; the MiGs appear soon after the second autopilot. Times are seconds
after the first flight frame (the original script's launch times minus 20 s).

    python -I misn1a_combat.py
"""
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402

STEPS = [  # (seconds after flight start, scan code, hold seconds, what)
    (4, 0x0B, 0.15, "0: full throttle"),
    (18, 0x50, 2.0, "down arrow: pull up"),
    (23, 0x26, 0.15, "L: gear up"),
    (40, 0x1E, 0.15, "A: autopilot"),
    (55, 0x1E, 0.15, "A: autopilot"),
    (57, 0x20, 0.15, "D"),
]


def frame():
    try:
        sc.stop_v86()
        d = sc.data_delta()
        f = sc.frame_counter(d) if d is not None else 0
    except Exception:  # DOSBox-X still connecting, or the game still loading
        f = 0
    try:
        sc.ex("RUN")
    except Exception:
        pass
    return f


def main():
    while frame() < 1:
        time.sleep(1)
    t0 = time.time()
    print("flight started", flush=True)
    for at, code, hold, what in STEPS:
        while time.time() - t0 < at:
            time.sleep(0.2)
        sc.key(code, hold)
        print("%5.1f s %s (frame %d)" % (time.time() - t0, what, frame()), flush=True)


if __name__ == "__main__":
    main()
