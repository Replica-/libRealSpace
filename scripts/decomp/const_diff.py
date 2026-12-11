"""Compare the immediate constants of matched routines: strike.asm (listing) against GOG STRIKE.EXE.

match_builds.py pairs routines by instruction shape with every immediate replaced by '*', so "1.000 identical"
says nothing about the numbers (thresholds, ranges, timings). This aligns each matched pair's shapes (difflib)
and reports aligned instructions whose plain numeric immediates differ (memory operands, symbols and offsets are
not compared; struct offsets inside brackets are not immediates).

    python -I const_diff.py [NAME ...]          (default: every routine named in src/, similarity >= 0.7)
    python -I const_diff.py --all               (every matched routine)
    --struct also prints the instructions only one build has (inserted, deleted, replaced)
"""
import collections
import csv
import difflib
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from match_builds import IDA_SKIP, block_start, fold, shape, split_ops  # noqa: E402
from capstone import CS_ARCH_X86, CS_MODE_16, Cs  # noqa: E402

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
ASM = os.path.join(ROOT, "doc", "decomp", "strike.asm")
MAP = os.path.join(ROOT, "doc", "decomp", "strike_gog_map.tsv")
FUNCS = os.path.join(ROOT, "out", "ghidra", "functions.txt")
EXE = "D:/Games/Strike Commander/STRIKE.EXE"


def ida_number(s):
    s = s.strip()
    m = re.fullmatch(r"(-?)([0-9][0-9A-Fa-f]*)h", s)
    if m:
        return int(m.group(1) + m.group(2), 16)
    m = re.fullmatch(r"-?[0-9]+", s)
    if m:
        return int(s)
    m = re.fullmatch(r"'(.)'", s)
    if m:
        return ord(m.group(1))
    return None


def cap_number(s):
    s = s.strip()
    m = re.fullmatch(r"(-?)0x([0-9a-f]+)", s)
    if m:
        return int(m.group(1) + m.group(2), 16)
    if re.fullmatch(r"-?[0-9]+", s):
        return int(s)
    return None


def imms(ops, conv):
    """the plain numeric operands (not memory, not symbols), as values masked to 32 bits"""
    out = []
    for o in ops:
        o = o.strip()
        if "[" in o or ":" in o:
            continue
        o = re.sub(r"^(byte|word|dword|large|small)\s+(ptr\s+)?", "", o, flags=re.I)
        v = conv(o)
        if v is not None:
            out.append(v & 0xFFFFFFFF)
    return out


def parse_ida(path, wanted):
    procs = {}
    cur = None
    proc_re = re.compile(r"^(\w+)\s+proc\s+(near|far)")
    with open(path, encoding="latin-1") as f:
        for line in f:
            m = proc_re.match(line)
            if m:
                cur = m.group(1) if m.group(1) in wanted else None
                if cur:
                    procs[cur] = []
                continue
            if cur is None:
                continue
            if re.match(r"^%s\s+endp" % re.escape(cur), line):
                cur = None
                continue
            if not line.startswith("\t\t"):
                m = re.match(r"^\w+:\s*(.*)", line)
                if not m or not m.group(1).strip():
                    continue
                body = m.group(1)
            else:
                body = line[2:]
            body = body.split(";", 1)[0].strip()
            if not body:
                continue
            words = body.split(None, 1)
            mn = words[0].lower()
            rest = words[1] if len(words) > 1 else ""
            if mn in IDA_SKIP:
                continue
            if mn in ("rep", "repe", "repne", "repz", "repnz", "lock"):
                w2 = rest.split(None, 1)
                mn = mn + " " + w2[0].lower()
                rest = w2[1] if len(w2) > 1 else ""
            rest = re.sub(r"\b(far|near|short|large|small)\b(\s+ptr)?", "", rest, flags=re.I)
            ops = split_ops(rest) if rest else []
            procs[cur].append((shape(mn, ops), imms(ops, ida_number), body))
    return procs


def parse_gog(path, wanted_linear):
    md = Cs(CS_ARCH_X86, CS_MODE_16)
    funcs = {}
    cur = None
    with open(path) as f:
        for line in f:
            p = line.split()
            if p[0] == "FUNC":
                lin = int(p[3], 16)
                cur = lin if lin in wanted_linear else None
                if cur is not None:
                    funcs[cur] = []
            elif p[0] == "RANGE" and len(p) > 3 and cur is not None:
                code = bytes.fromhex(p[3])
                rlin = int(p[1], 16)
                for ins in md.disasm(code, 0):
                    ops = split_ops(ins.op_str) if ins.op_str else []
                    ops = [re.sub(r"^(byte|word|dword|qword|tbyte) ptr ", "", o.strip()) for o in ops]
                    funcs[cur].append((shape(ins.mnemonic, ops), imms(ops, cap_number),
                                       "%05X %s %s" % (rlin + ins.address, ins.mnemonic, ins.op_str)))
    return funcs


def fold_pairs(seq):
    """fold() on (shape, imms, text) triples"""
    toks = [s for s, _, _ in seq]
    keep = []
    i = 0
    while i < len(toks):
        if toks[i] == "nop" and toks[i + 1:i + 3] == ["push cs", "call *"]:
            i += 1
            continue
        if toks[i] == "push cs" and i + 1 < len(toks) and toks[i + 1] == "call *":
            i += 1
            continue
        keep.append(seq[i])
        i += 1
    return keep


def noise(x, y):
    """data-segment addresses that moved between the builds (GOG's are 50h-400h lower) and stack adjustments"""
    if re.search(r"\b(sp|esp)\b", x[0]):
        return True
    for a, b in zip(x[1], y[1]):
        if a == b or (a & 0xFFFF) == (b & 0xFFFF):
            continue
        if 0x400 <= a <= 0x7000 and 0x400 <= b <= 0x7000 and 0x50 <= a - b <= 0x400:
            continue
        return False
    return True


def cited_names():
    names = set()
    for dp, _, fs in os.walk(os.path.join(ROOT, "src")):
        for fn in fs:
            if fn.endswith((".cpp", ".h")):
                txt = open(os.path.join(dp, fn), encoding="utf-8", errors="ignore").read()
                names.update(re.findall(r"\b(sub_[0-9A-F]{3,6})\b", txt))
    return names


def main():
    rows = {r["old_name"]: r for r in csv.DictReader(open(MAP, encoding="utf-8"), delimiter="\t")}
    args = sys.argv[1:]
    struct = "--struct" in args
    args = [a for a in args if a != "--struct"]
    if args == ["--all"]:
        names = [n for n, r in rows.items() if r["gog_linear"] and float(r["similarity"] or 0) >= 0.7]
    elif args:
        names = args
    else:
        names = [n for n in cited_names() if n in rows and rows[n]["gog_linear"] and
                 float(rows[n]["similarity"] or 0) >= 0.7]
    wanted = set(names)
    linear = {int(rows[n]["gog_linear"], 16): n for n in names}
    ida = parse_ida(ASM, wanted)
    gog = parse_gog(FUNCS, set(linear))
    # a routine Ghidra cut short (no gog_len in the map): disassemble the EXE from its file offset instead, for
    # a little more than the listing's instruction count
    exe = None
    for lin, name in linear.items():
        r = rows[name]
        if r["gog_len"] or not r["gog_file"]:
            continue
        exe = exe or open(EXE, "rb").read()
        md = Cs(CS_ARCH_X86, CS_MODE_16)
        start = int(r["gog_file"], 16)
        want = int(int(r["old_len"] or 0) * 1.15) + 8
        seq = []
        for ins in md.disasm(exe[start:start + want * 8], 0):
            ops = split_ops(ins.op_str) if ins.op_str else []
            ops = [re.sub(r"^(byte|word|dword|qword|tbyte) ptr ", "", o.strip()) for o in ops]
            seq.append((shape(ins.mnemonic, ops), imms(ops, cap_number),
                        "%05X %s %s" % (lin + ins.address, ins.mnemonic, ins.op_str)))
            if len(seq) >= want:
                break
        gog[lin] = seq
    total = 0
    for lin, name in sorted(linear.items(), key=lambda kv: kv[1]):
        a = fold_pairs(ida.get(name, []))
        b = fold_pairs(gog.get(lin, []))
        if not a or not b:
            continue
        sm = difflib.SequenceMatcher(None, [x[0] for x in a], [x[0] for x in b], autojunk=False)
        diffs = []
        for tag, i1, i2, j1, j2 in sm.get_opcodes():
            if tag != "equal":
                if struct:
                    diffs.append(("%s listing:" % tag, ""))
                    diffs += [("  - " + a[i][2], "") for i in range(i1, i2)]
                    diffs += [("", "  + " + b[j][2]) for j in range(j1, j2)]
                continue
            for k in range(i2 - i1):
                x, y = a[i1 + k], b[j1 + k]
                if x[1] and y[1] and len(x[1]) == len(y[1]) and x[1] != y[1]:
                    if noise(x, y):
                        continue
                    diffs.append((x[2], y[2]))
        if diffs:
            total += 1
            r = rows[name]
            print("== %s (%s, similarity %s, GOG %s %s)" % (name, r["old_seg"], r["similarity"], r["gog_block"],
                                                          r["gog_linear"]))
            for x, y in diffs:
                print("   listing: %-40s GOG: %s" % (x[:40], y))
    print("%d routines with differing constants (of %d compared)" % (total, len(names)))


if __name__ == "__main__":
    main()
