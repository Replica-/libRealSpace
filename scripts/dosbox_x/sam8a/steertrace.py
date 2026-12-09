"""steertrace.py SECONDS: in the running original (GOG), which missiles the MISS steering (sub_42738, Ghidra
4EBE:0304, live CS = load + 3EBE) is called for. Every ~0.7 s it arms a breakpoint there, collects the calls of one
frame (several stops, one per missile steered), and prints them with every live missile (vtable 2842h) and the
player, so a missile flying without steering shows up as missing from the calls. The steering's argument is the
missile's dynamics record: +2 the missile object, +35h the tracked object, +39h the seeker flag.
"""
import math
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
CS, IP = load + 0x3EBE, 0x0304
sc.ex("BPDEL *")
sc.ex("RUN")


def w(seg, off, n=2):
    return struct.unpack("<H" if n == 2 else "<i", sc.mem("%X:%X" % (seg, off & 0xFFFF), n))[0]


def pos(off):
    x, y, z = (v / 256.0 for v in struct.unpack("<iii", sc.mem("%X:%X" % (ds, off + 0x12), 12)))
    return (x, z, -y)


def at_bp():
    r = sc.regs("CS EIP")
    return r[0] == CS and (r[1] & 0xFFFF) == IP and r == sc.regs("CS EIP")


t0 = time.time()
while time.time() - t0 < secs:
    time.sleep(0.7)
    sc.stop_v86()
    sc.ex("BP %04X:%04X" % (CS, IP))
    sc.ex("RUN")
    calls = []
    frame = None
    t1 = time.time()
    while time.time() - t1 < 3 and len(calls) < 8:
        time.sleep(0.1)
        if not at_bp():
            continue
        ss, sp = sc.regs("SS ESP")
        dyn = w(ss, (sp & 0xFFFF) + 4)
        f = sc.frame_counter(delta)
        if frame is None:
            frame = f
        elif f != frame:
            break
        m = w(ds, dyn + 2)
        calls.append((dyn, m, w(ds, dyn + 0x35), sc.mem("%X:%X" % (ds, dyn + 0x39), 1)[0]))
        sc.ex("BPDEL *")
        sc.ex("RUN")  # step past the entry; the next call of this frame stops at the re-armed breakpoint
        time.sleep(0.05)
        sc.stop_v86()
        sc.ex("BP %04X:%04X" % (CS, IP))
        sc.ex("RUN")
    sc.ex("BPDEL *")
    sc.stop_v86()
    d = sc.mem("%X:0" % ds, 0x10000)
    f = sc.frame_counter(delta)
    pp = struct.unpack_from("<H", d, 0x5092)[0]
    px, py, pz = (v / 256.0 for v in struct.unpack_from("<iii", d, pp + 0x12))
    player = (px, pz, -py)
    live = []
    for off in range(0, 0x10000 - 0x60, 2):
        if struct.unpack_from("<H", d, off)[0] != 0x2842:
            continue
        x, y, z = (v / 256.0 for v in struct.unpack_from("<iii", d, off + 0x12))
        mpos = (x, z, -y)
        if math.dist(mpos, player) < 30000:
            live.append("%04X (%.0f %.0f %.0f) d %.0f" % (off, mpos[0], mpos[1], mpos[2], math.dist(mpos, player)))
    sc.ex("RUN")
    print("frame %s/%d player (%.0f %.0f %.0f) steer: %s | missiles: %s" % (
        frame, f, player[0], player[1], player[2],
        " ".join("dyn %04X msl %04X +35h %04X +39h %d" % c for c in calls) or "-", "  ".join(live)), flush=True)
sc.stop_v86()
sc.ex("BPDEL *")
sc.ex("RUN")
