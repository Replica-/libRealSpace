"""Track objects of the original over time: frame counter, frame time and positions of given DS objects.

    python -I track.py SECONDS PERIOD DS_PTR... [--player]
Positions are printed in the remake's axes (x, z up, -y). dt is the frame step dword_70458 (24.8 s).
Start the mission first (start.py). The game is stopped for a moment at each sample.
"""
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402


def main():
    secs, period = float(sys.argv[1]), float(sys.argv[2])
    ptrs = [int(x, 16) for x in sys.argv[3:] if not x.startswith("--")]
    t0 = time.time()
    load = delta = None
    while time.time() - t0 < secs:
        try:
            sc.stop_v86()
            if load is None:
                load = sc.strike_load()
                delta = sc.data_delta()
            ds = load + 0x6C4C
            frame = sc.frame_counter(delta)
            dt = struct.unpack("<i", sc.phys(delta + 0x70458, 4))[0] / 256.0
            if "--player" in sys.argv:
                ptrs_now = ptrs + [struct.unpack("<H", sc.mem("%X:5092" % ds, 2))[0]]
            else:
                ptrs_now = ptrs
            out = []
            for p in ptrs_now:
                x, y, z = struct.unpack("<iii", sc.mem("%X:%X" % (ds, p + 0x12), 12))
                out.append("%04X (%.1f, %.1f, %.1f)" % (p, x / 256, z / 256, -y / 256))
            print("frame %5d dt %.4f  %s" % (frame, dt, "  ".join(out)), flush=True)
            sc.ex("RUN")
            if frame == 0:  # still loading: stopping the game often while it loads overlays breaks it
                load = None
                time.sleep(5)
                continue
        except Exception:  # still loading
            load = None
            try:
                sc.ex("RUN")
            except Exception:
                pass
            time.sleep(5)
            continue
        time.sleep(period)


if __name__ == "__main__":
    main()
