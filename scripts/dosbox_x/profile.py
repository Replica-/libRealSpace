"""Name what the original game is running: sample call stacks, or catch breakpoints.

Each stack frame is found in GOG's STRIKE.EXE by its bytes (overlay code runs from wherever the
overlay manager loaded it, and loaded code has its far-call segments relocated, which are
wildcarded), then named by the Ghidra function containing it and the strike.asm routine mapped
to that function in out/ghidra/build_map.tsv.

    python -I profile.py sample N [out.tsv]
        stop the game N times; count the routines on the stack (anywhere / innermost)
    python -I profile.py break HITS IMAGE_OFFSET...
        breakpoints at GOG image offsets (main image only: overlays move); print the stack at
        each of HITS hits, then remove them
"""
import bisect
import collections
import os
import re
import struct
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
import sc  # noqa: E402

EXE = os.path.join(ROOT, "out", "dosbox_x", "game", "STRIKE.EXE")
GH = os.path.join(ROOT, "out", "ghidra")


class Namer:
    def __init__(self):
        self.data = open(EXE, "rb").read()
        self.funcs = []  # (file offset, ghidra address, linear)
        for line in open(os.path.join(GH, "functions.txt")):
            if line.startswith("FUNC "):
                p = line.split()
                self.funcs.append((int(p[4], 16), p[2], int(p[3], 16)))
        self.funcs.sort()
        self.keys = [f[0] for f in self.funcs]
        self.names = {}
        for line in open(os.path.join(GH, "build_map.tsv")):
            p = line.rstrip("\n").split("\t")
            if len(p) > 6 and p[5] and p[5] != "gog_file":
                self.names[int(p[4], 16)] = "%s(%.2f)" % (p[0], float(p[6]))
        self.cache = {}

    def locate(self, raw):
        """File offset of the code at a stack address, from 12 bytes before + 12 after it."""
        if raw in self.cache:
            return self.cache[raw]
        pat = b""
        i = 0
        while i < len(raw):
            if raw[i] == 0x9A and i + 4 < len(raw):
                pat += re.escape(raw[i:i + 3]) + b".."
                i += 5
            else:
                pat += re.escape(raw[i:i + 1])
                i += 1
        hits = [m.start() for m in re.finditer(pat, self.data, re.S)][:2]
        if len(hits) == 1:
            self.cache[raw] = hits[0] + 12
            return self.cache[raw]
        votes = collections.Counter()
        for k in range(0, len(raw) - 5, 3):
            chunk = raw[k:k + 6]
            start, found = 0, []
            while len(found) < 8:
                j = self.data.find(chunk, start)
                if j < 0:
                    break
                found.append(j)
                start = j + 1
            if len(found) < 8:
                for j in found:
                    votes[j - k + 12] += 1
        res = None
        best = votes.most_common(2)
        if best and best[0][1] >= 3 and (len(best) == 1 or best[1][1] < best[0][1]):
            res = best[0][0]
        self.cache[raw] = res
        return res

    def name(self, fo):
        j = bisect.bisect_right(self.keys, fo) - 1
        if j < 0:
            return "?"
        f = self.funcs[j]
        return "%s %s" % (f[1], self.names.get(f[2], "-"))

    def stack(self, at_entry=False):
        """[(cs:ip, file offset or None, name)] innermost first; the game must be stopped in V86.
        at_entry: stopped on a far routine's first instruction, so its caller is at SS:SP
        (the BP chain starts at the caller's caller)."""
        cs, ip, ss, bp, sp = sc.regs("CS EIP SS EBP ESP")
        frames = [(cs, ip & 0xFFFF)]
        if at_entry:
            rip, rcs = struct.unpack("<2H", sc.mem("%X:%X" % (ss, sp & 0xFFFF), 4))
            frames.append((rcs, rip))
        bp &= 0xFFFF
        for _ in range(16):
            if bp == 0:
                break
            old, rip, rcs = struct.unpack("<3H", sc.mem("%X:%X" % (ss, bp), 6))
            if rcs == 0:
                break
            frames.append((rcs, rip))
            if old <= bp:
                break
            bp = old
        out = []
        for fcs, fip in frames:
            lin = fcs * 16 + fip
            try:
                raw = sc.phys(lin - 12, 24) if 12 <= lin < 0x100000 else b""
            except OSError:
                raw = b""
            fo = self.locate(bytes(raw)) if raw else None
            nm = self.name(fo) if fo is not None else "outside/unknown"
            out.append(("%04x:%04x" % (fcs, fip), fo, nm))
        return out


def sample(n, out_path=None):
    namer = Namer()
    anywhere, inner = collections.Counter(), collections.Counter()
    rows = []
    for s in range(n):
        sc.stop_v86()
        st = namer.stack()
        for nm in {f[2] for f in st}:
            anywhere[nm] += 1
        inner[st[0][2]] += 1
        rows += [(s, k) + f for k, f in enumerate(st)]
        sc.ex("RUN")
        time.sleep(0.15)
    print("on the stack in N of %d samples:" % n)
    for nm, c in anywhere.most_common(60):
        print("%4d %4d  %s" % (c, inner[nm], nm))
    if out_path:
        with open(out_path, "w") as w:
            for r in rows:
                w.write("\t".join("" if x is None else (("%X" % x) if isinstance(x, int) and k == 3 else str(x))
                                  for k, x in enumerate(r)) + "\n")


def breaks(hits, offsets):
    namer = Namer()
    sc.stop_v86()
    load = sc.strike_load()
    sc.ex("BPDEL *")
    bps = set()
    # Use the Ghidra segment of the function (Ghidra loads the image at 1000h; code runs with that CS).
    for off in offsets:
        fo = off + 0x8200
        j = bisect.bisect_right(namer.keys, fo) - 1
        gseg = int(namer.funcs[j][1].split(":")[0], 16) - 0x1000
        cs = load + gseg
        ip = load * 16 + off - cs * 16
        sc.ex("BP %04X:%04X" % (cs, ip))
        bps.add((cs, ip))
        print("breakpoint %04X:%04X for image %X (%s)" % (cs, ip, off, namer.name(fo)))
    sc.ex("RUN")
    got = 0
    t0 = time.time()
    while got < hits and time.time() - t0 < 300:
        time.sleep(0.3)
        r = sc.ex("EV CS EIP EFLAGS")[-1].split()
        time.sleep(0.2)
        r2 = sc.ex("EV CS EIP EFLAGS")[-1].split()
        # Register reads while running return a stale snapshot: a hit is two equal reads at a breakpoint.
        if r != r2 or (int(r[0], 16), int(r[1], 16) & 0xFFFF) not in bps:
            continue
        got += 1
        print("hit %d at %s:%s" % (got, r[0], r[1]))
        for k, (a, fo, nm) in enumerate(namer.stack(at_entry=True)):
            print("   %2d %s %s %s" % (k, a, ("%X" % fo) if fo is not None else "-", nm))
        sc.ex("RUN")
    sc.stop_v86()
    sc.ex("BPDEL *")
    sc.ex("RUN")


if __name__ == "__main__":
    if sys.argv[1] == "sample":
        sample(int(sys.argv[2]), sys.argv[3] if len(sys.argv) > 3 else None)
    elif sys.argv[1] == "break":
        breaks(int(sys.argv[2]), [int(a, 16) for a in sys.argv[3:]])
