"""Fly a mission from its start with m3c_watch.py's keys and save a state AT seconds after the flight starts (the keys
due before then are pressed; the rest are not).

    python -I fly_save.py AT NAME        (after start.py MISSION; e.g. 57 misn5c_mirages after MISN-5C's 2nd autopilot)
"""
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import sc  # noqa: E402
import states  # noqa: E402
import misn1a_combat as m  # noqa: E402
from m3c_watch import KEYS  # noqa: E402


def main():
    at, name = float(sys.argv[1]), sys.argv[2]
    time.sleep(55)  # polling while the game loads breaks it
    while m.frame() < 1:
        time.sleep(5)
    t0 = time.time()
    pending = [k for k in KEYS if k[0] < at]
    while time.time() - t0 < at:
        time.sleep(0.2)
        while pending and time.time() - t0 >= pending[0][0]:
            _, code, hold, what = pending.pop(0)
            sc.key(code, hold)
            print("%6.1f s key %s" % (time.time() - t0, what), flush=True)
    print(states.save(name))


if __name__ == "__main__":
    main()
