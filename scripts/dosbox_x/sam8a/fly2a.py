"""Fly MISN-2A in the running original with the remake's sam2a.txt inputs (start it with start.py MISN-2A first):
misn1a_combat's take-off, gear and two autopilots, then two more autopilots, hands off afterwards.

    python -I fly2a.py
"""
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import sc  # noqa: E402
import misn1a_combat as m  # noqa: E402

STEPS = m.STEPS[:5] + [(70, 0x1E, 0.15, "A: autopilot"), (85, 0x1E, 0.15, "A: autopilot")]


def main():
    time.sleep(55)  # polling while the game loads breaks it
    while m.frame() < 1:
        time.sleep(5)
    t0 = time.time()
    print("flight started", flush=True)
    for at, code, hold, what in STEPS:
        while time.time() - t0 < at:
            time.sleep(0.2)
        sc.key(code, hold)
        print("%5.1f s %s (frame %d)" % (time.time() - t0, what, m.frame()), flush=True)


if __name__ == "__main__":
    main()
