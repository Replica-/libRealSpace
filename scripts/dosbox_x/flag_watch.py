"""Poll some GOG DS words / bytes in the running original and print every change (with the game frame):
DS:509Ch (the handle that GOG's 11h call and camera auto-switch test, +55h == player), DS:1645h / 1652h (the
listing's byte_6E4C0 'store fired at the player' and its latch), DS:164Ch / 165Eh (GOG's ground-site flag and latch).

    python -I flag_watch.py SECONDS [OUT]
"""
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402


def main():
    secs = float(sys.argv[1])
    out = open(sys.argv[2], "w") if len(sys.argv) > 2 else None
    sc.stop_v86()
    load = sc.strike_load()
    delta = sc.data_delta()
    ds = load + 0x6C4C
    sc.ex("RUN")
    last = None
    t0 = time.time()
    while time.time() - t0 < secs:
        time.sleep(0.15)
        sc.stop_v86()
        frame = sc.frame_counter(delta)
        h509c = struct.unpack("<H", sc.mem("%X:509C" % ds, 2))[0]
        tgt = struct.unpack("<H", sc.mem("%X:%X" % (ds, h509c + 0x55), 2))[0] if h509c else 0
        player = struct.unpack("<H", sc.mem("%X:5092" % ds, 2))[0]
        f = sc.mem("%X:1640" % ds, 0x22)
        sc.ex("RUN")
        state = (h509c, tgt, f[0x05], f[0x12], f[0x0C], f[0x1E])
        if state != last:
            line = "frame %d 509C %04X (+55 %04X, player %04X) 1645 %d 1652 %d 164C %d 165E %d" % (
                (frame, h509c, tgt, player) + state[2:])
            print(line, flush=True)
            if out:
                out.write(line + "\n")
                out.flush()
            last = state
    sc.stop_v86()
    sc.ex("RUN")


if __name__ == "__main__":
    main()
