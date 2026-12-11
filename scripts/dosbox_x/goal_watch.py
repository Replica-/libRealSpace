"""Log the AI goal calls of one pilot in the running original, with their return values (AL / AX at the return
point): the combat goal 1521:0d8a, its target selection 1632:011e and the wander 17cd:0936 (GOG_AI_BEHAVIOURS.md).
Each routine takes the pilot as its first (far) argument; only calls for pilot segment PSEG are logged (0: all) (the
Learjet's pilot is B0DE:0004 in MISN-2A, as maneuver_watch.py reads it). Flies MISN-2A up to the first autopilot,
then arms the breakpoints 7 s later (DOSBOX_X_DEBUGGER_CRASH.md). After a hit it runs to the caller's return point
and re-arms there, as radio_queue_watch.py does.

    python -I goal_watch.py PSEG SECONDS [OUT] [--now]
"""
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402
import misn1a_combat as m  # noqa: E402
import m2_watch  # noqa: E402

ROUTINES = [(0x1521, 0x0D8A, "combat"), (0x1632, 0x011E, "target"), (0x17CD, 0x0936, "wander")]


def main():
    now = "--now" in sys.argv
    argv = [a for a in sys.argv if a != "--now"]
    pseg, secs = int(argv[1], 16), float(argv[2])
    out = open(argv[3], "w") if len(argv) > 3 else None

    def emit(s):
        print(s, flush=True)
        if out:
            out.write(s + "\n")
            out.flush()

    if not now:
        time.sleep(55)
        while m.frame() < 1:
            time.sleep(5)
        t0 = time.time()
        for at, code, hold, what in m2_watch.STEPS[:4]:
            while time.time() - t0 < at:
                time.sleep(0.2)
            sc.key(code, hold)
            emit("%6.1f s key %s" % (time.time() - t0, what))
        time.sleep(7)
    sc.stop_v86()
    load = sc.strike_load()
    delta = sc.data_delta()
    entries = {(load + seg - 0x1000, off): name for seg, off, name in ROUTINES}

    def arm():
        sc.ex("BPDEL *")
        for cs, ip in entries:
            sc.ex("BP %04X:%04X" % (cs, ip))

    arm()
    sc.ex("RUN")
    t0 = time.time()
    while time.time() - t0 < secs:
        time.sleep(0.05)
        r = sc.regs("CS EIP")
        key = (r[0], r[1] & 0xFFFF)
        if key not in entries or r != sc.regs("CS EIP"):
            continue
        name = entries[key]
        ss, sp = sc.regs("SS ESP")
        st = sc.mem("%X:%X" % (ss, sp & 0xFFFF), 12)
        ret_ip, ret_cs, a_off, a_seg, a2 = struct.unpack_from("<5H", st, 0)
        frame = sc.frame_counter(delta)
        if a_seg != pseg:
            sc.ex("BPDEL *")  # step past this call, then re-arm
            sc.ex("BP %04X:%04X" % (ret_cs, ret_ip))
        else:
            sc.ex("BPDEL *")
            sc.ex("BP %04X:%04X" % (ret_cs, ret_ip))
        sc.ex("RUN")
        t1 = time.time()
        ax = None
        while time.time() - t1 < 10:
            time.sleep(0.05)
            r = sc.regs("CS EIP")
            if r[0] == ret_cs and (r[1] & 0xFFFF) == ret_ip and r == sc.regs("CS EIP"):
                ax = sc.regs("EAX")[0] & 0xFFFF
                break
        else:
            sc.stop_v86()
        if a_seg == pseg or pseg == 0:
            emit("%6.1f s frame %d %s(%04X:%04X, %04X) -> %s" % (
                time.time() - t0, frame, name, a_seg, a_off, a2, "?" if ax is None else "%04X" % ax))
        arm()
        sc.ex("RUN")
    sc.stop_v86()
    sc.ex("BPDEL *")
    sc.ex("RUN")


if __name__ == "__main__":
    main()
