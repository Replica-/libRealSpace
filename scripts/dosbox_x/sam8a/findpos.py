"""findpos.py X UP Z [TOL]: scan the original's DS for int32 24.8 positions (x, -z, up) near a remake point."""
import sys, struct
sys.path.insert(0, r"D:\development\librealspace\scripts\dosbox_x")
import sc
X, UP, Z = (float(a) for a in sys.argv[1:4])
tol = float(sys.argv[4]) if len(sys.argv) > 4 else 3000
sc.stop_v86()
load = sc.strike_load(); ds = load + 0x6C4C
d = sc.mem("%X:0" % ds, 0x10000)
sc.ex("RUN")
for off in range(0, 0x10000 - 12, 2):
    x, y, z = struct.unpack_from("<iii", d, off)
    if abs(x / 256 - X) < tol and abs(-y / 256 - Z) < tol and abs(z / 256 - UP) < tol:
        base = off - 0x12
        vt = struct.unpack_from("<H", d, base)[0] if base >= 0 else -1
        print("DS:%04X pos (%.0f %.0f %.0f)  obj DS:%04X vt %04X" % (off, x / 256, z / 256, -y / 256, base, vt))
