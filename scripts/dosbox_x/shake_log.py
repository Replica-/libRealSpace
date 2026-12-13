"""Log the player's orientation every frame around a hit, in the running original, from a save state.

    python -I shake_log.py STATE [SECONDS] [OUT.txt]

GOG's plane update method (Ghidra 488d:0368, listing seg087 loc_3E115) first moves the plane (lcall 3772:06df,
listing sub_3D31D), then, for the player, runs the hit shake: timer at object +68h, sign word +6Dh, rotations of the
frame at +2Ch (488d:0414 pitch, 488d:0426 roll). Two logging breakpoints, only for the player (SI = DS:[5092h]):
  A  488d:0389, after the motion step: the frame (+2Ch, 24h bytes: 3 rows of 3 int32 /256), timer and sign;
  B  488d:0446, after the shake (where both paths meet): the same.
The game keeps running. Prints per frame: A's frame, then B's if it differs.
"""
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402
import bplog  # noqa: E402
import states  # noqa: E402


def frame_text(b):
    m = struct.unpack_from("<9i", b, 0)
    return " ".join("%5d" % v for v in m)


def main():
    state = sys.argv[1]
    secs = float(sys.argv[2]) if len(sys.argv) > 2 else 90.0
    out = open(sys.argv[3], "w") if len(sys.argv) > 3 else None
    states.load(state)
    sc.stop_v86()
    load = sc.strike_load()
    ds = load + 0x6C4C
    obj = struct.unpack("<H", sc.mem("%X:5092" % ds, 2))[0]
    cs = load + 0x388D
    sc.ex("BPDEL *")
    bplog.open_log()
    specs = ("IF=SI,%X" % obj, "M=DS:%X,24" % (obj + 0x2C), "M=DS:%X,8" % (obj + 0x68))
    a = bplog.add("%X:0389" % cs, *specs, resume=False)
    b = bplog.add("%X:0446" % cs, *specs, resume=False)
    rd = bplog.Reader(from_start=True)
    sc.ex("RUN")
    t0 = time.time()
    n = 0
    while time.time() - t0 < secs:
        time.sleep(2)
        for r in rd.lines():
            fr = r["mem"][0][2]
            tm = r["mem"][1][2]
            timer, mode = struct.unpack_from("<iB", tm, 0)
            sign = struct.unpack_from("<h", tm, 5)[0]
            line = "%s t=%.3f %s timer %6d sign %2d" % ("A" if r["id"] == a else "B", r["t"], frame_text(fr), timer,
                                                       sign)
            n += 1
            if out:
                out.write(line + "\n")
            if timer > -2000:
                print(line, flush=True)
    sc.stop_v86()
    bplog.delete(a)
    bplog.delete(b)
    sc.ex("RUN")
    print("%d lines" % n)


if __name__ == "__main__":
    main()
