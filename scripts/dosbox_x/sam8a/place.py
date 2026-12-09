"""place.py X UP Z : write the original player's object position (remake axes x, up, z) and report course"""
import sys, struct, time, os
sys.path.insert(0, r"D:\development\librealspace\scripts\dosbox_x")
import sc
X, UP, Z = (float(a) for a in sys.argv[1:4])
sc.stop_v86()
load = sc.strike_load(); ds = load + 0x6C4C
p = struct.unpack("<H", sc.mem("%X:5092" % ds, 2))[0]
a = struct.unpack("<iii", sc.mem("%X:%X" % (ds, p + 0x12), 12))
print("player obj %04X before (%.0f %.0f %.0f)" % (p, a[0]/256, a[2]/256, -a[1]/256))
b = struct.pack("<iii", int(X*256), int(-Z*256), int(UP*256))
sc.ex("SM %X:%X %s" % (ds, p + 0x12, " ".join("%02X" % c for c in b)))
sc.ex("RUN"); time.sleep(1.0); sc.stop_v86()
c = struct.unpack("<iii", sc.mem("%X:%X" % (ds, p + 0x12), 12))
print("after 1 s (%.0f %.0f %.0f)" % (c[0]/256, c[2]/256, -c[1]/256))
sc.ex("RUN")
