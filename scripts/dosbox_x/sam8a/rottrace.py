"""rottrace.py SECONDS [MSL]: one MISS steering call (GOG sub_42738) at a time, in the running original: at the
return point after the target-velocity call (4EBE:03E7) it reads the missile's matrix DS:5542 (0x30 bytes), the aim
delta bp-60h.. (target - missile), lead bp-14h and target velocity bp-78h..; then at the return point after the
pitch rotation (4EBE:05C7) the matrix again, the roll angle bp-20h, the roll actually applied (bp-2Ch / bp-34h when
moved by 180), the raw pitch bp-3Ch and the clamped pitch bp-38h. Only calls whose dyn +2 is MSL (default any).
Prints raw hex of the matrices and the int32 words, for working out the rotation conventions.
"""
import struct
import sys
import time

sys.path.insert(0, r"D:\development\librealspace\scripts\dosbox_x")
import sc

secs = float(sys.argv[1])
want = int(sys.argv[2], 16) if len(sys.argv) > 2 else None
sc.stop_v86()
load = sc.strike_load()
delta = sc.data_delta()
ds = load + 0x6C4C
CS = load + 0x3EBE
sc.ex("BPDEL *")


def stop_at(ip, timeout=3):
    sc.stop_v86()
    sc.ex("BPDEL *")
    sc.ex("BP %04X:%04X" % (CS, ip))
    sc.ex("RUN")
    t1 = time.time()
    while time.time() - t1 < timeout:
        time.sleep(0.05)
        r = sc.regs("CS EIP")
        if r[0] == CS and (r[1] & 0xFFFF) == ip and r == sc.regs("CS EIP"):
            return True
    return False


def i32s(seg, off, n):
    return struct.unpack("<%di" % n, sc.mem("%X:%X" % (seg, off & 0xFFFF), 4 * n))


t0 = time.time()
while time.time() - t0 < secs:
    if not stop_at(0x03E7):
        continue
    si, bp, ss = sc.regs("ESI EBP SS")
    si &= 0xFFFF
    bp &= 0xFFFF
    msl = struct.unpack("<H", sc.mem("%X:%X" % (ds, si + 2), 2))[0]
    if want is not None and msl != want:
        sc.ex("BPDEL *")
        sc.ex("RUN")
        time.sleep(0.05)
        continue
    f = sc.frame_counter(delta)
    m0 = sc.mem("%X:5542" % ds, 0x30)
    aim = i32s(ss, bp - 0x60, 3)
    tv = i32s(ss, bp - 0x78, 3)
    lead = i32s(ss, bp - 0x14, 1)[0]
    vel = i32s(ds, si + 8, 3)
    if not stop_at(0x05C7):
        print("frame %d msl %04X: second stop missed" % (f, msl), flush=True)
        continue
    bp2 = sc.regs("EBP")[0] & 0xFFFF
    m2 = sc.mem("%X:5542" % ds, 0x30)
    roll, roll_a, roll_b, praw, pitch = (i32s(ss, bp2 - o, 1)[0] for o in (0x20, 0x2C, 0x34, 0x3C, 0x38))
    aim2 = i32s(ss, bp2 - 0x60, 3)
    print("frame %d msl %04X lead %d aim %s tv %s vel %s" % (f, msl, lead, aim, tv, vel), flush=True)
    print("  roll %d (+180: %d, -180: %d) pitch raw %d clamped %d aim in rolled body frame %s" % (
        roll, roll_a, roll_b, praw, pitch, aim2), flush=True)
    print("  m0 %s" % " ".join("%d" % v for v in struct.unpack("<12i", m0)), flush=True)
    print("  m2 %s" % " ".join("%d" % v for v in struct.unpack("<12i", m2)), flush=True)
    sc.ex("BPDEL *")
    sc.ex("RUN")
    time.sleep(1.0)
sc.stop_v86()
sc.ex("BPDEL *")
sc.ex("RUN")
