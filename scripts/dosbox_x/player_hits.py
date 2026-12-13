"""Log the hits on the player and what they do to it, in the running original, from a save state.

    python -I player_hits.py STATE [SECONDS] [PERIOD] [OUT.txt]

Loads STATE (states.py, e.g. misn4a_su27), then hands off. Logging breakpoints (bplog.py) keep the game running:
  - the aircraft hit handler stub (load + 6B45h:0020), only for the player: the partner's vtable (3032h = gun round)
    and the zone byte (low byte of the dword argument);
  - the kill handler stub (load + 6B42h:0020), only for the player;
  - the damage spread ovr079 stub (load + 6B25h:0020), only for the player's record (object word +45h): the record
    before the call and the call's amount and zone.
Every PERIOD s (default 2) it prints the player's position, speed (flight block velocity) and the record's damage.
Ends at the player's kill or after SECONDS (default 150). PH_PLANES=1 adds every other aircraft's distance, speed and
the angle of its velocity off the line to the player (0 = flying straight at it).
"""
import math
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402
import bplog  # noqa: E402
import states  # noqa: E402
from lock5a import record_text  # noqa: E402
from tu20_hits import ZONES  # noqa: E402
import objects  # noqa: E402


def w(seg, off):
    return struct.unpack("<H", sc.mem("%X:%X" % (seg, off & 0xFFFF), 2))[0]


def main():
    args = sys.argv[1:]
    state = args[0]
    secs = float(args[1]) if len(args) > 1 else 150.0
    period = float(args[2]) if len(args) > 2 else 2.0
    out = open(args[3], "w") if len(args) > 3 else None

    def emit(s):
        print(s, flush=True)
        if out:
            out.write(s + "\n")
            out.flush()

    states.load(state)
    sc.stop_v86()
    load = sc.strike_load()
    ds = load + 0x6C4C
    obj = w(ds, 0x5092)
    delta = sc.data_delta()
    fphys = 0x70466 + delta  # the frame counter, word_70466
    fspec = "M=%X:%X,2" % (fphys >> 4, fphys & 0xF)
    sc.ex("BPDEL *")
    bplog.open_log()
    hit_id = bplog.add("%X:0020" % (load + 0x6B45), "IFW=SS:SP+8,%X" % obj, "M=SS:SP,10", fspec, resume=False)
    kill_id = bplog.add("%X:0020" % (load + 0x6B42), "IFW=SS:SP+8,%X" % obj, resume=False)
    dmg_id = bplog.add("%X:0020" % (load + 0x6B25), "IFW=@SS:SP+4.45,%X" % obj, "M=@SS:SP+4,47", "M=SS:SP,C",
                       resume=False)
    emit("state %s, player object %04X" % (state, obj))
    rd = bplog.Reader(from_start=True)
    rec_at = None
    t0 = time.time()
    done = False
    sc.ex("RUN")
    while time.time() - t0 < secs and not done:
        time.sleep(period)
        sc.stop_v86()
        try:
            for r in rd.lines():
                tt = r.get("t", 0)
                if r["id"] == hit_id:
                    st = r["mem"][0][2]
                    partner, a8 = struct.unpack_from("<HI", st, 0xA)
                    hf = struct.unpack("<H", r["mem"][1][2])[0] if r["mem"][1] else -1
                    emit("  HIT t=%s frame %d partner %04X vt %04X zone %s a8 %08X" % (
                        tt, hf, partner, w(ds, partner),
                        ZONES[a8 & 0xFF] if (a8 & 0xFF) < len(ZONES) else a8 & 0xFF, a8))
                elif r["id"] == kill_id:
                    emit("  KILL t=%s" % tt)
                    done = True
                elif r["id"] == dmg_id:
                    seg, off, rec = r["mem"][0]
                    amount, zone = struct.unpack_from("<HH", r["mem"][1][2], 8)
                    rec_at = (seg, off)
                    emit("  DMG t=%s amount %d zone %s before: %s" % (
                        tt, amount, ZONES[zone & 0xFF] if (zone & 0xFF) < len(ZONES) else zone, record_text(rec)))
            o = sc.mem("%X:%X" % (ds, obj), 0x60)
            vt = struct.unpack_from("<H", o, 0)[0]
            x, y, z = (v / 256.0 for v in struct.unpack_from("<iii", o, 0x12))
            blk = struct.unpack_from("<H", o, 0x51)[0]
            vel = struct.unpack_from("<iii", sc.mem("%X:%X" % (ds, blk), 0x14), 8) if blk else (0, 0, 0)
            sp = math.sqrt(sum((v / 256.0) ** 2 for v in vel))
            line = "%6.1f s frame %d vt %04X pos (%8.0f, %6.0f, %8.0f) speed %.1f climb %.1f" % (
                time.time() - t0, sc.frame_counter(delta), vt, x, z, -y, sp, vel[2] / 256.0)
            if rec_at:
                line += " | " + record_text(sc.mem("%X:%X" % rec_at, 0x47))
            emit(line)
            if os.environ.get("PH_PLANES") == "1":
                # PH_PLANES=1: every other aircraft's distance, speed and nose angle off the line to the player
                a, _ = objects.read_ds()
                rows, _ = objects.objects(a, {0x25F6: "plane"})
                for p, *_ in rows:
                    if p == obj:
                        continue
                    po = sc.mem("%X:%X" % (ds, p), 0x60)
                    px, py, pz = (v / 256.0 for v in struct.unpack_from("<iii", po, 0x12))
                    pb = struct.unpack_from("<H", po, 0x51)[0]
                    pv = struct.unpack_from("<iii", sc.mem("%X:%X" % (ds, pb), 0x14), 8) if pb else (0, 0, 0)
                    d = (x - px, y - py, z - pz)
                    dn = math.sqrt(sum(c * c for c in d)) or 1.0
                    vn = math.sqrt(sum((c / 256.0) ** 2 for c in pv)) or 1.0
                    cosang = sum(d[i] * pv[i] / 256.0 for i in range(3)) / (dn * vn)
                    emit("     %04X d %6.0f v %5.1f off %5.1f deg" % (
                        p, dn, vn, math.degrees(math.acos(max(-1.0, min(1.0, cosang))))))
            if os.environ.get("PH_RAW") == "1" and blk:
                # PH_RAW=1: the object (80h bytes) and its flight block (180h bytes) in hex, to find what a hit changes
                emit("   obj " + sc.mem("%X:%X" % (ds, obj), 0x80).hex())
                emit("   blk " + sc.mem("%X:%X" % (ds, blk), 0x180).hex())
        finally:
            sc.ex("RUN")
    sc.stop_v86()
    for i in (hit_id, kill_id, dmg_id):
        bplog.delete(i)
    sc.ex("RUN")


if __name__ == "__main__":
    main()
