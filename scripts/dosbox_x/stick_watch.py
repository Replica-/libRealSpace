"""Read the player's stick in the running original while the pull key is held and after it is released: the player
object DS:[5092], its far pointer +7 to the control block, the pitch stick at +1Fh and roll at +23h (24.8).

    python -I stick_watch.py [SCANCODE_HEX] [HOLD_SECONDS]
"""
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402


def s32(x):
    return x - 2 ** 32 if x >= 2 ** 31 else x


def read():
    sc.stop_v86()
    delta = sc.data_delta()
    ds = sc.strike_load() + 0x6C4C
    obj = struct.unpack("<H", sc.mem("%X:5092" % ds, 2))[0]
    off, seg = struct.unpack("<HH", sc.mem("%X:%X" % (ds, obj + 7), 4))
    c = sc.mem("%X:%X" % (seg, off), 0x30)
    pitch = s32(struct.unpack_from("<I", c, 0x1F)[0]) / 256.0
    roll = s32(struct.unpack_from("<I", c, 0x23)[0]) / 256.0
    f = sc.frame_counter(delta)
    sc.ex("RUN")
    return "frame %d pitch %.3f roll %.3f" % (f, pitch, roll)


def main():
    code = int(sys.argv[1], 16) if len(sys.argv) > 1 else 0x50
    hold = float(sys.argv[2]) if len(sys.argv) > 2 else 1.5
    print("idle " + read(), flush=True)
    sc.stop_v86()
    sc.ex("OUTP 64 D2")
    sc.ex("OUTP 60 %02X" % code)
    sc.ex("RUN")
    t0 = time.time()
    while time.time() - t0 < hold:
        time.sleep(0.1)
        print("held " + read(), flush=True)
    sc.stop_v86()
    sc.ex("OUTP 64 D2")
    sc.ex("OUTP 60 %02X" % (code | 0x80))
    sc.ex("RUN")
    for _ in range(4):
        time.sleep(0.1)
        print("free " + read(), flush=True)


if __name__ == "__main__":
    main()
