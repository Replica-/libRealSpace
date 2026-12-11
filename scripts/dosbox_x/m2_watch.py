"""MISN-2A comparison run in the original (start it with start.py MISN-2A first): flies fly2a's inputs (take-off,
gear, four autopilots, hands off afterwards) and samples every aircraft (name, position) every PERIOD s.

    python -I m2_watch.py SECONDS PERIOD [OUT.txt]

Each sample: frame counter, frame step dt, game seconds (sum of frames x dt between samples) and one row per
plane object (vtable 25F6), with its name (+1Eh), position in the remake's axes (x, up, z = -y) and its distance
to the player. A plane that leaves the object list (shot down and removed) stops showing. The sample line also
carries the mission flags (m2_flags.py).
The keys go out between samples (sc.key while running). Stops the game for a moment at each sample.
"""
import math
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402
import misn1a_combat as m  # noqa: E402
import objects  # noqa: E402
import m2_flags  # noqa: E402

STEPS = m.STEPS[:5] + [(70, 0x1E, 0.15, "A: autopilot"), (85, 0x1E, 0.15, "A: autopilot")]


def name(a, p):
    q = struct.unpack_from("<H", a, p + 0x1E)[0]
    return a[q:q + 12].split(b"\0")[0].decode("latin-1") if q else "?"


def main():
    secs, period = float(sys.argv[1]), float(sys.argv[2])
    out = open(sys.argv[3], "w") if len(sys.argv) > 3 else None

    def emit(s):
        print(s, flush=True)
        if out:
            out.write(s + "\n")
            out.flush()

    time.sleep(55)  # polling while the game loads breaks it
    while m.frame() < 1:
        time.sleep(5)
    t0 = time.time()
    emit("flight started")
    steps = list(STEPS)
    last_frame, game_s, next_sample = None, 0.0, 0.0
    while time.time() - t0 < secs:
        now = time.time() - t0
        while steps and now >= steps[0][0]:
            at, code, hold, what = steps.pop(0)
            sc.key(code, hold)
            emit("%6.1f s key %s" % (time.time() - t0, what))
            now = time.time() - t0
        if now < next_sample:
            time.sleep(0.2)
            continue
        next_sample = now + period
        try:
            a, frame = objects.read_ds()
        except Exception as e:  # overlay load in progress
            emit("%6.1f s sample failed: %s" % (now, e))
            continue
        dt = struct.unpack("<i", sc.phys(objects._cache["delta"] + 0x70458, 4))[0] / 256.0
        sc.ex("RUN")
        if last_frame is not None:
            game_s += (frame - last_frame) * dt
        last_frame = frame
        rows, player = objects.objects(a, {0x25F6: "plane"})
        pp = [r for r in rows if r[0] == player]
        px, py, pz = pp[0][3:6] if pp else (0, 0, 0)
        try:
            flags = " ".join(str(f) for f in m2_flags.read()[5])
        except Exception as e:
            flags = "? (%s)" % e
        emit("%6.1f s frame %d dt %.4f game %.1f s flags %s" % (now, frame, dt, game_s, flags))
        for p, vt, kind, x, y, z in rows:
            d = math.sqrt((x - px) ** 2 + (y - py) ** 2 + (z - pz) ** 2)
            emit("   DS:%04X %-10s (%9.1f, %7.1f, %9.1f) d %7.0f%s" % (
                p, name(a, p), x, z, -y, d, "  PLAYER" if p == player else ""))


if __name__ == "__main__":
    main()
