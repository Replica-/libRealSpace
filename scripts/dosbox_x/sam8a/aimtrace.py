"""aimtrace.py SECONDS: the original's MISS steering (sub_42738, GOG 4EBE:0304) right after the lead is added
(listing loc_42882 = +14Ah, live CS = load + 3EBE, IP 044E). Logs, about twice a second, the missile (dyn +2), the
aim vector to the target before and after the lead (bp-60h/-5Ch/-58h after; target - missile from the globals
dword_7287A.. / dword_72886..), the lead (bp-14h, 8.8 s) and the target velocity the method [vt+4Ch] gave
(bp-78h/-74h/-70h). All 24.8, printed in the remake's axes (x, up, z = east, up, -north).
"""
import struct
import sys
import time

sys.path.insert(0, r"D:\development\librealspace\scripts\dosbox_x")
import sc

secs = float(sys.argv[1])
sc.stop_v86()
load = sc.strike_load()
delta = sc.data_delta()
ds = load + 0x6C4C
CS, IP = load + 0x3EBE, 0x03E7  # return point of call [vt+4Ch] (a block start; mid-block IPs never stop)
sc.ex("BPDEL *")


def v3(seg, off):
    x, y, z = struct.unpack("<iii", sc.mem("%X:%X" % (seg, off & 0xFFFF), 12))
    return "(%.0f %.0f %.0f)" % (x / 256, z / 256, -y / 256)


t0 = time.time()
while time.time() - t0 < secs:
    sc.stop_v86()
    sc.ex("BP %04X:%04X" % (CS, IP))
    sc.ex("RUN")
    t1 = time.time()
    hit = False
    while time.time() - t1 < 3:
        time.sleep(0.1)
        r = sc.regs("CS EIP")
        if r[0] == CS and (r[1] & 0xFFFF) == IP and r == sc.regs("CS EIP"):
            hit = True
            break
    if hit:
        si, bp, ss = sc.regs("ESI EBP SS")
        si &= 0xFFFF
        bp &= 0xFFFF
        msl = struct.unpack("<H", sc.mem("%X:%X" % (ds, si + 2), 2))[0]
        lead = struct.unpack("<i", sc.mem("%X:%X" % (ss, bp - 0x14), 4))[0] / 256
        f = sc.frame_counter(delta)
        print("frame %d msl %04X lead %.3f aim (no lead yet) %s target v %s missile v %s" % (
            f, msl, lead, v3(ss, bp - 0x60), v3(ss, bp - 0x78), v3(ds, si + 8)), flush=True)
    sc.ex("BPDEL *")
    sc.ex("RUN")
    time.sleep(0.4)
sc.stop_v86()
sc.ex("BPDEL *")
sc.ex("RUN")
