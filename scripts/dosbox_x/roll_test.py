"""Hold the roll key in the flying original and sample the player's roll rate and the roll law's inputs.

GOG's roll command (5401:0be2, strike.asm sub_48C30) and roll authority (5401:2e7d, sub_4AF35) work on the player's
flight block (SI = A0ECh in MISN-1A):
    [SI+08h] roll rate (24.8 deg/s)          [SI+4Ch] roll acceleration limit (24.8, JDYN +47h)
    [SI+92h] max rate (24.8, JDYN +71h)      [SI+7Ah] the plane's roll gain (8.8; strike.asm: global dword_72A20)
    [SI+50h] stall alpha (u8, JDYN +4Bh)     [SI+5Eh] control speed (24.8, JDYN +59h)
    [SI+96h] flags (word; bits 7-8: a three-state field, 2 = roll authority x 0x99/256)
The authority is max rate / (flow - (stall - 5) + 1) when flow = |(alpha, beta)| passes stall - 5, then x speed /
control speed under the control speed; the command is stick / 16 x authority, clamped to max rate x gain; the rate
moves towards it by at most the acceleration limit x frame step a frame.

    python -I roll_test.py OUT.tsv [HOLD_SECONDS] [SCANCODE]     (4B = left arrow, 4D = right)
"""
import math
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402

SI = 0xA0EC


def main():
    out = open(sys.argv[1], "w")
    hold = float(sys.argv[2]) if len(sys.argv) > 2 else 3.0
    code = int(sys.argv[3], 16) if len(sys.argv) > 3 else 0x4B
    sc.stop_v86()
    load = sc.strike_load()
    delta = sc.data_delta()
    ds = load + 0x6C4C
    blk = sc.mem("%X:%X" % (ds, SI), 0xA0)
    i32 = lambda o: struct.unpack_from("<i", blk, o)[0] / 256.0  # noqa: E731
    print("max rate %.2f  accel limit %.2f  gain %.3f  stall %d  control speed %.1f  flags %04X (field %d)" % (
        i32(0x92), i32(0x4C), i32(0x7A), blk[0x50], i32(0x5E), struct.unpack_from("<H", blk, 0x96)[0],
        (struct.unpack_from("<H", blk, 0x96)[0] >> 7) & 3), flush=True)
    out.write("# max_rate %.3f accel_limit %.3f gain %.3f stall %d control_speed %.2f\n" % (
        i32(0x92), i32(0x4C), i32(0x7A), blk[0x50], i32(0x5E)))
    sc.ex("RUN")
    out.write("frame\tstep\talt\tspeed\troll_rate\tkey\n")

    def sample(key):
        sc.stop_v86()
        f = sc.frame_counter(delta)
        step = struct.unpack("<i", sc.phys(0x70458 + delta, 4))[0] / 256.0
        b = sc.mem("%X:CA98" % ds, 0x14)
        rate = struct.unpack("<i", sc.mem("%X:%X" % (ds, SI + 8), 4))[0] / 256.0
        sc.ex("RUN")
        alt = struct.unpack_from("<i", b, 0)[0] / 256.0
        vx, vy, vz = (x / 256.0 for x in struct.unpack_from("<iii", b, 8))
        spd = math.sqrt(vx * vx + vy * vy + vz * vz)
        row = "%d\t%.4f\t%.1f\t%.1f\t%.2f\t%s" % (f, step, alt, spd, rate, key)
        out.write(row + "\n")
        print(row, flush=True)
        time.sleep(0.1)

    for _ in range(3):
        sample("-")
    sc.ex("OUTP 64 D2")
    sc.ex("OUTP 60 %02X" % code)
    t0 = time.time()
    while time.time() - t0 < hold:
        sample("roll")
    sc.ex("OUTP 64 D2")
    sc.ex("OUTP 60 %02X" % (code | 0x80))
    for _ in range(8):
        sample("-")
    out.close()


if __name__ == "__main__":
    main()
