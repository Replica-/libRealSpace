"""Track objects of the running original while holding the player at a fixed point (MISN-1C: time the C-130's route
without the player's jet ending the mission). Every PERIOD seconds: stop, log the frame, the frame step dt and the
objects' positions (remake axes x, up, z), add frames x dt to a game clock, write the player's object back to
HOLD, run.

    python -I hold_track.py SECONDS PERIOD HOLD_X HOLD_UP HOLD_Z DS_OBJ...
"""
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402


def main():
    secs, period = float(sys.argv[1]), float(sys.argv[2])
    hx, hup, hz = (float(a) for a in sys.argv[3:6])
    objs = [int(a, 16) for a in sys.argv[6:]]
    sc.stop_v86()
    load = sc.strike_load()
    ds = load + 0x6C4C
    delta = sc.data_delta()
    sc.ex("RUN")
    hold = struct.pack("<iii", int(hx * 256), int(-hz * 256), int(hup * 256))
    clock = 0.0
    last = None
    t0 = time.time()
    while time.time() - t0 < secs:
        sc.stop_v86()
        frame = sc.frame_counter(delta)
        dt = struct.unpack("<i", sc.phys(0x70458 + delta, 4))[0] / 256.0
        if last is not None:
            clock += (frame - last) * dt
        last = frame
        parts = []
        for o in objs:
            vt = struct.unpack("<H", sc.mem("%X:%X" % (ds, o), 2))[0]
            x, y, z = struct.unpack("<iii", sc.mem("%X:%X" % (ds, o + 0x12), 12))
            parts.append("%04X vt %04X (%.0f, %.0f, %.0f)" % (o, vt, x / 256.0, z / 256.0, -y / 256.0))
        player = struct.unpack("<H", sc.mem("%X:5092" % ds, 2))[0]
        sc.ex("SM %X:%X %s" % (ds, player + 0x12, " ".join("%02X" % c for c in hold)))
        sc.ex("RUN")
        print("t %7.1f s  frame %6d dt %.4f  %s" % (clock, frame, dt, "  ".join(parts)), flush=True)
        time.sleep(period)


if __name__ == "__main__":
    main()
