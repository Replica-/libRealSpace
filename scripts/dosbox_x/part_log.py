"""Mission part state changes in the original (MISN-8A, GAPS item 33): fly the mission from its start with
m3c_watch.py's keys, arm logging breakpoints ARM seconds after the flight starts and write one line per call of
GOG's part routines (seg 5c6a = listing seg114, all exact matches):

- activate   5c6a:1b63 (listing sub_5247D)  the part's bit 0 set
- deactivate 5c6a:15ee (listing sub_5242A)  bit 0 cleared, the part's object removed
- destroy    5c6a:1b9a (listing sub_524B4)  bit 1 set
- scene      5c6a:29d0 (listing sub_532EA)  the current-scene check, logged only when the scene changes

Each line: DOSBox time (ms), the routine, the part's first word (its PART id) and bytes +31h..+39h, +52h.

    python -I part_log.py ARM SECONDS OUT.txt        (after start.py MISN-8A; e.g. 25 120)
"""
import os
import re
import struct
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import sc  # noqa: E402
import bplog  # noqa: E402
import misn1a_combat as m  # noqa: E402
from m3c_watch import KEYS  # noqa: E402

ROUTINES = [(0x1B63, "activate"), (0x15EE, "deactivate"), (0x1B9A, "destroy")]


def main():
    arm, secs, out_path = float(sys.argv[1]), float(sys.argv[2]), sys.argv[3]
    time.sleep(55)  # polling while the game loads breaks it
    while m.frame() < 1:
        time.sleep(5)
    t0 = time.time()
    pending = list(KEYS)
    armed = False
    ids = {}
    while pending or not armed:
        time.sleep(0.2)
        while pending and time.time() - t0 >= pending[0][0]:
            at, code, hold, what = pending.pop(0)
            sc.key(code, hold)
            print("%6.1f s key %s" % (time.time() - t0, what), flush=True)
        if not armed and time.time() - t0 >= arm:
            sc.stop_v86()
            load = sc.strike_load()
            cs = load + 0x5C6A - 0x1000
            sc.ex("BPDEL *")
            bplog.open_log()
            for off, what in ROUTINES:
                # far argument: the part record (SS:SP+4 at entry, after the far return address)
                ids[bplog.add("%X:%X" % (cs, off), "M=@SS:SP+4,60", "M=SS:SP,4", "M=SS:BP,8", resume=False)] = what
            sc.ex("RUN")
            armed = True
            print("%6.1f s armed" % (time.time() - t0), flush=True)
    time.sleep(max(0.0, arm + secs - (time.time() - t0)))
    sc.stop_v86()
    sc.ex("BPDEL *")
    sc.ex("RUN")
    time.sleep(1)
    with open(out_path, "w") as out:
        for line in open(bplog.LOG):
            t = re.search(r" t=([\d.]+)", line)
            i = re.search(r"id=(\d+) ", line)
            mem = re.findall(r"M\d=\S+?:\S+?:([0-9A-Fa-f?]+)", line)
            if not t or not i or not mem:
                continue
            blob = bytes.fromhex(mem[0].replace("?", "0"))
            pid = struct.unpack_from("<H", blob, 0)[0]
            # the far return into the caller (SS:SP at entry), then the caller's frame (SS:BP at entry = the
            # caller's BP: +2 its own far return)
            ret = bytes.fromhex(mem[1].replace("?", "0")) if len(mem) > 1 else b"\0" * 4
            frame = bytes.fromhex(mem[2].replace("?", "0")) if len(mem) > 2 else b"\0" * 8
            s = "t %s %-10s part %3d  +31..39 %s  +52 %04X  from %04X:%04X, its caller %04X:%04X" % (
                t.group(1), ids.get(int(i.group(1)), "?"), pid, blob[0x31:0x3A].hex(),
                struct.unpack_from("<H", blob, 0x52)[0], struct.unpack_from("<H", ret, 2)[0],
                struct.unpack_from("<H", ret, 0)[0], struct.unpack_from("<H", frame, 4)[0],
                struct.unpack_from("<H", frame, 2)[0])
            out.write(s + "\n")
            print(s)


if __name__ == "__main__":
    main()
