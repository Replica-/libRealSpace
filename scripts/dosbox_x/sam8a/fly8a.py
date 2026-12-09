"""Original MISN-8A, remake samrun8a inputs: throttle at 1 s, gear at 25 s (no pull)."""
import sys, time
sys.path.insert(0, r"D:\development\librealspace\scripts\dosbox_x")
import sc
import misn1a_combat as m
while m.frame() < 1:
    time.sleep(5)
t0 = time.time()
print("flight started", flush=True)
for at, code, hold, what in [(1, 0x0B, 0.15, "throttle"), (25, 0x26, 0.15, "gear")]:
    while time.time() - t0 < at:
        time.sleep(0.2)
    sc.key(code, hold)
    print("%5.1f s %s (frame %d)" % (time.time() - t0, what, m.frame()), flush=True)
