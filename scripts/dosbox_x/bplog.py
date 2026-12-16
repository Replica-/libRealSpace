"""Logging breakpoints: the patched DOSBox-X debugger writes a line at each hit and lets the game run on, so nothing
round-trips through Python and the game's timing is not disturbed (see start.py for the patched build).

    python -I bplog.py add SEG:OFF [SPEC...]   e.g. add 7DF1:0020 "IFW=@SS:SP+4.45,8DDC" "M=@SS:SP+4,47" M=SS:SP,10
    python -I bplog.py list | del ID | clear
    python -I bplog.py tail [SECONDS]           print the lines as they come (decoded)

SPEC tokens (evaluated at the hit; hex numbers, registers and + - * / & | expressions as in the debugger):
    IFW=SEG:OFF,VALUE    log only when the word there equals VALUE (IFNW: differs)
    IF=EXPR,VALUE        log only when the expression equals VALUE (IFN: differs), e.g. IF=AX,3
    M=SEG:OFF,LEN        dump LEN bytes; M=@SEG:OFF,LEN dumps from the far pointer stored at SEG:OFF,
                         M=@SEG:OFF.DISP,LEN from DISP bytes past it (the same '@' and '.' work in IFW)
    STOP                 also stop in the debugger after the line is written (then poll as before)
add() stops the game in V86 mode to set one and lets it run again (the address is taken in the CPU mode of the
moment, as for BP). BPDEL * deletes these too. A save state does not keep breakpoints.

The lines go to out/dosbox_x/bplog.txt (BPLOGFILE, opened by open_log()). Each one:
    BPLOG id=1 hit=5 t=123456.789 CS:EIP=7DF1:00000020 EAX=... FL=... M0=SSSS:OOOO:<hex> M1=...
t is DOSBox-X's emulated time in ms (PIC_FullIndex).
"""
import os
import re
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import sc  # noqa: E402

# DBX_BPLOG: another file for a second instance (with DBX_WORK / DBX_CMD_PORT), so two never share one
LOG = os.environ.get("DBX_BPLOG") or os.path.join(os.path.dirname(os.path.dirname(HERE)), "out", "dosbox_x", "bplog.txt")
_ID = re.compile(r"id=(\d+)")


def open_log(fresh=True):
    """Point DOSBox-X's logging-breakpoint output at LOG (emptied first unless fresh=False)."""
    sc.ex("BPLOGFILE")  # close it, so the file can be emptied
    if fresh and os.path.exists(LOG):
        os.remove(LOG)
    sc.ex("BPLOGFILE " + LOG)


def add(addr, *spec, stop=False, resume=True):
    """Set a logging breakpoint at 'SEG:OFF'; returns its id. Like BP, it is set with the game stopped in V86 mode
    (the address is taken in the CPU mode of that moment) and armed by RUN: add() stops the game first and, with
    resume (the default), lets it run again afterwards. Pass resume=False when the caller is stopped and goes on."""
    line = "BPLOG %s %s%s" % (addr, " ".join(spec), " STOP" if stop else "")
    sc.stop_v86()
    out = sc.ex(line)
    if resume:
        sc.ex("RUN")
    for l in out:
        m = _ID.search(l)
        if m and "logging breakpoint" in l:
            return int(m.group(1))
    raise sc.DebuggerError("no id in %r" % out)


def delete(bp_id):
    sc.ex("BPLOGDEL %X" % bp_id)


def parse(line):
    """One log line -> dict: id, hit, t, regs {name: int}, mem [(seg, off, bytes)]."""
    rec = {"regs": {}, "mem": []}
    for tok in line.split()[1:]:
        k, _, v = tok.partition("=")
        if k in ("id", "hit"):
            rec[k] = int(v)
        elif k == "t":
            rec[k] = float(v)
        elif k == "CS:EIP":
            cs, eip = v.split(":")
            rec["regs"]["CS"], rec["regs"]["EIP"] = int(cs, 16), int(eip, 16)
        elif re.fullmatch(r"M\d+", k):
            if v == "?":
                rec["mem"].append(None)
                continue
            seg, off, data = v.split(":")
            rec["mem"].append((int(seg, 16), int(off, 16),
                               bytes(int(data[i:i + 2], 16) if data[i:i + 2] != "??" else 0
                                     for i in range(0, len(data), 2))))
        elif v:
            rec["regs"][k] = int(v, 16)
    return rec


class Reader:
    """Reads new lines from LOG as they are written."""

    def __init__(self, from_start=False):
        self.pos = 0 if from_start or not os.path.exists(LOG) else os.path.getsize(LOG)
        self.part = ""

    def lines(self):
        if not os.path.exists(LOG):
            return []
        with open(LOG, "r", encoding="latin-1") as f:
            f.seek(self.pos)
            data = f.read()
            self.pos = f.tell()
        data = self.part + data
        out = data.split("\n")
        self.part = out.pop()
        return [parse(l) for l in out if l.startswith("BPLOG ")]

    def wait(self, pred=lambda r: True, timeout=60.0, poll=0.1):
        """The first new line for which pred holds, or None after timeout seconds."""
        t0 = time.time()
        while time.time() - t0 < timeout:
            for r in self.lines():
                if pred(r):
                    return r
            time.sleep(poll)
        return None


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    what = sys.argv[1]
    if what == "add":
        if not os.path.exists(LOG):
            open_log()
        print("id", add(sys.argv[2], *sys.argv[3:]))
    elif what == "list":
        print("\n".join(sc.ex("BPLIST")))
    elif what == "del":
        delete(int(sys.argv[2]))
    elif what == "clear":
        sc.ex("BPDEL *")
    elif what == "tail":
        secs = float(sys.argv[2]) if len(sys.argv) > 2 else 60.0
        rd = Reader()
        t0 = time.time()
        while time.time() - t0 < secs:
            for r in rd.lines():
                print(r, flush=True)
            time.sleep(0.2)
    else:
        print(__doc__)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main())
