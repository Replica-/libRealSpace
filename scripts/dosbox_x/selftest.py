"""Check the DOSBox-X setup on a running game (start.py MISN-1A, ~60 s in): memory layout, frame counter,
a code breakpoint, a key press (F2 chase view) and screenshots before/after.

    python scripts/dosbox_x/selftest.py
"""
import os
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402

OUT = sc.WORK
print("PING", sc.dbg("PING")[-1])
sc.stop_v86()
load = sc.strike_load()
delta = sc.data_delta()
f1 = sc.frame_counter(delta)
print("STRIKE load segment %04X, data delta %X, frame %d" % (load, delta, f1))
sc.ex("RUN")
time.sleep(3)
sc.stop_v86()
f2 = sc.frame_counter(delta)
print("frame after 3 s: %d (%s)" % (f2, "running" if f2 > f1 else "NOT ADVANCING"))
cs, ip = sc.regs("CS EIP")
sc.ex("BPDEL *")
sc.ex("BP %04X:%04X" % (cs, ip))
sc.ex("RUN")
time.sleep(1.5)
stop = sc.ex("EV CS EIP")[-1]
time.sleep(0.5)
same = stop == sc.ex("EV CS EIP")[-1]
print("code breakpoint %04x:%04x -> stopped at %s %s" % (cs, ip, stop, "OK" if same and stop == "%x %x" % (cs, ip) else "?"))
sc.ex("BPDEL *")
sc.ex("RUN")
subprocess.run([sys.executable, os.path.join(os.path.dirname(__file__), "shot.py"), os.path.join(OUT, "selftest_f1.png")])
sc.key(0x3C)  # F2: chase view
time.sleep(2)
subprocess.run([sys.executable, os.path.join(os.path.dirname(__file__), "shot.py"), os.path.join(OUT, "selftest_f2.png")])
sc.key(0x3B)  # F1: back to the cockpit
