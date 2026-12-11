"""Log the radio messages the running original queues and shows (GOG, both routines exact matches of the listing):
  queue 27b1:0096 = sub_1EAC5 (sender's radio record far, recipient near, message number): the remake's
        SCMission::queueRadio; mission messages (PLAY MESSAGE) and AI calls alike. A zero recipient queues nothing.
        GOG keeps the queue at DS:0E6E count, 4EA4 life (8.0 s), 4EC4 recipient, 4ED4 record, 4EF4 number.
  show  27b1:042c = sub_1EE5B (record far, recipient far, number, retries), called by the delivery sub_1EC46; its
        return value (AX, read at the return point) says whether the message went on show (the remake's
        "RADIO shown"); 0 means it stays queued and is tried again.
Each hit prints the frame, the sender's record (one per radio profile: compare with the remake's `msgs` tables)
and the message number. After a hit it runs to the caller's return point and re-arms there, still stopped, so no
call is missed (a timed re-arm missed the second of two messages queued in one frame). Optionally flies MISN-2A
first with m2_watch's keys (take-off, gear, four autopilots, hands off).

    python -I radio_queue_watch.py SECONDS [OUT] [--fly2a]
"""
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402

ENTRIES = {0x0096: "queue", 0x042C: "show"}  # CS = load + 17B1h (Ghidra 27b1)


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    secs = float(args[0])
    out = open(args[1], "w") if len(args) > 1 else None
    steps = []
    if "--fly2a" in sys.argv:
        import m2_watch
        import misn1a_combat as m
        time.sleep(55)  # polling while the game loads breaks it
        while m.frame() < 1:
            time.sleep(5)
        steps = list(m2_watch.STEPS)

    def emit(s):
        print(s, flush=True)
        if out:
            out.write(s + "\n")
            out.flush()

    sc.stop_v86()
    load = sc.strike_load()
    delta = sc.data_delta()
    cs = load + 0x17B1

    def arm():
        sc.ex("BPDEL *")
        for ip in ENTRIES:
            sc.ex("BP %04X:%04X" % (cs, ip))

    arm()
    sc.ex("RUN")
    t0 = time.time()
    while time.time() - t0 < secs:
        now = time.time() - t0
        if steps and now >= steps[0][0]:
            at, code, hold, what = steps.pop(0)
            sc.key(code, hold)
            emit("%6.1f s key %s" % (now, what))
        time.sleep(0.05)
        r = sc.regs("CS EIP")
        if r[0] != cs or (r[1] & 0xFFFF) not in ENTRIES or r != sc.regs("CS EIP"):
            continue
        name = ENTRIES[r[1] & 0xFFFF]
        ss, sp = sc.regs("SS ESP")
        st = sc.mem("%X:%X" % (ss, sp & 0xFFFF), 16)
        ret_ip, ret_cs = struct.unpack_from("<2H", st, 0)
        if name == "queue":
            m_off, m_seg, to, num = struct.unpack_from("<4H", st, 4)
            line = "queue from %04X:%04X to %04X message %02X" % (m_seg, m_off, to, num & 0xFF)
        else:
            m_off, m_seg, r_off, r_seg, num = struct.unpack_from("<5H", st, 4)
            line = "show  from %04X:%04X to %04X message %02X" % (m_seg, m_off, r_off, num & 0xFF)
        frame = sc.frame_counter(delta)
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
        if name == "show":
            line += " -> %s" % ("shown" if ax else "not shown (stays queued)" if ax == 0 else "?")
        emit("%6.1f s frame %d %s" % (now, frame, line))
        arm()
        sc.ex("RUN")
    sc.stop_v86()
    sc.ex("BPDEL *")
    sc.ex("RUN")


if __name__ == "__main__":
    main()
