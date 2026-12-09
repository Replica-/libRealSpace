"""Original MISN-8A SAM run: wait for the game to load, take off as the remake's samrun8a.txt (throttle, gear),
put the player 12 km before STASAMLN#45 (1000 up), then scan DS for the SAM sites' objects a few times.

    python -I run8a.py [SCANS [X UP Z]]     (default placement 44400 2493 -29100, engine axes)
"""
import os
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
PY = [sys.executable, "-I"]
time.sleep(55)  # polling while the game loads breaks it (Runtime overlay error)
subprocess.run(PY + [os.path.join(HERE, "fly8a.py")], check=True)
time.sleep(4)
subprocess.run(PY + [os.path.join(HERE, "place.py")] + (sys.argv[2:5] if len(sys.argv) > 4 else ["44400", "2493", "-29100"]), check=True)
for i in range(int(sys.argv[1]) if len(sys.argv) > 1 else 3):
    time.sleep(3)
    print("-- scan", i, flush=True)
    subprocess.run(PY + [os.path.join(HERE, "findpos.py"), "50000", "1500", "-28000", "8000"])
