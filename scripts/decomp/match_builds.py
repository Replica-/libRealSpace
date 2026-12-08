"""Map routines of doc/decomp/strike.asm (IDA, older STRIKE.EXE build) to GOG STRIKE.EXE.

Input: strike.asm and out/ghidra/functions.txt (from ghidra/StrikeOverlays.java).
Each routine becomes a token list: mnemonic plus operand shape (register names kept,
everything else '*'), so IDA's symbolic text and capstone's raw text compare equal.
Pass 1 pairs identical token lists that are unique on both sides; pass 2 pairs the rest by
best similarity (4-gram index, then difflib ratio).

    python -I match_builds.py strike.asm functions.txt out.tsv [STRIKE.EXE overlays.txt [confirmed.tsv]]
"""
import collections
import difflib
import re
import sys

from capstone import CS_ARCH_X86, CS_MODE_16, Cs

REGS = set("al ah ax eax bl bh bx ebx cl ch cx ecx dl dh dx edx si esi di edi bp ebp sp esp "
           "cs ds es ss fs gs st".split())
MNEM = {"jz": "je", "jnz": "jne", "jc": "jb", "jnae": "jb", "jnb": "jae", "jnc": "jae",
        "jnbe": "ja", "jna": "jbe", "jnge": "jl", "jnl": "jge", "jnle": "jg", "jng": "jle",
        "jpe": "jp", "jpo": "jnp", "retn": "ret", "lcall": "call", "ljmp": "jmp", "fwait": "wait",
        "repe": "repz", "repne": "repnz", "sal": "shl", "xlatb": "xlat", "loope": "loopz",
        "loopne": "loopnz", "setz": "sete", "setnz": "setne", "cmovz": "cmove", "iret": "iret"}


def shape(mn, ops):
    mn = mn.lower()
    parts = mn.split()
    parts = [MNEM.get(p, p) for p in parts]
    mn = " ".join(parts)
    if mn.endswith(("movsb", "movsw", "movsd", "stosb", "stosw", "stosd", "lodsb", "lodsw",
                    "scasb", "scasw", "cmpsb", "cmpsw", "insb", "outsb", "insw", "outsw")):
        return mn  # string ops: operands are implicit in IDA, explicit in capstone
    mn = {"cwde": "cbw", "cdq": "cwd"}.get(mn, mn)  # IDA shows the 66h prefix as a separate db
    if mn in ("xlat", "cbw", "cwd"):
        return mn
    out = []
    for o in ops:
        o = o.strip().lower()
        if not o:
            continue
        out.append(o if o in REGS else "*")
    if mn in ("call", "jmp") and not (len(out) == 1 and out[0] in REGS):
        out = ["*"]  # near/far, direct/indirect all look alike
    if mn == "imul" and len(out) == 3 and out[0] == out[1]:
        out = [out[0], out[2]]
    if mn == "xchg":
        out = sorted(out)
    return mn + (" " + ",".join(out) if out else "")


def fold(toks):
    """Treat Borland's same-segment far call (nop; push cs; call near) like a plain far call."""
    res = []
    i = 0
    while i < len(toks):
        if toks[i] == "nop" and toks[i + 1:i + 3] == ["push cs", "call *"]:
            i += 1
            continue
        if toks[i] == "push cs" and i + 1 < len(toks) and toks[i + 1] == "call *":
            i += 1
            continue
        res.append(toks[i])
        i += 1
    return res


def split_ops(s):
    depth, cur, res = 0, "", []
    for ch in s:
        if ch == "[" or ch == "(":
            depth += 1
        elif ch == "]" or ch == ")":
            depth -= 1
        if ch == "," and depth == 0:
            res.append(cur)
            cur = ""
        else:
            cur += ch
    res.append(cur)
    return res


IDA_SKIP = {"db", "dw", "dd", "align", "assume", "org", "public", "extrn", "even"}


def parse_ida(path):
    procs = collections.OrderedDict()
    cur = None
    seg = None
    proc_re = re.compile(r"^(\w+)\s+proc\s+(near|far)")
    seg_re = re.compile(r"^(\w+)\s+segment\s")
    with open(path, encoding="latin-1") as f:
        for line in f:
            m = seg_re.match(line)
            if m:
                seg = m.group(1)
                continue
            m = proc_re.match(line)
            if m:
                cur = m.group(1)
                procs[cur] = {"seg": seg, "kind": m.group(2), "toks": [], "calls": [], "jmps": []}
                continue
            if cur is None:
                continue
            if re.match(r"^%s\s+endp" % re.escape(cur), line):
                cur = None
                continue
            if not line.startswith("\t\t"):
                # labels like "loc_123:" possibly followed by an instruction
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
            procs[cur]["toks"].append(shape(mn, split_ops(rest) if rest else []))
            if mn in ("call", "jmp"):
                t = rest.strip()
                if re.fullmatch(r"sub_[0-9A-F]+", t):
                    procs[cur]["calls" if mn == "call" else "jmps"].append(t)
                elif mn == "call":
                    procs[cur]["calls"].append(None)  # indirect: keeps positions aligned
    return procs


def parse_ghidra(path):
    md = Cs(CS_ARCH_X86, CS_MODE_16)
    funcs = collections.OrderedDict()
    cur = None
    with open(path) as f:
        for line in f:
            p = line.split()
            if p[0] == "FUNC":
                cur = p[2]
                funcs[cur] = {"name": p[1], "linear": int(p[3], 16), "file": int(p[4], 16), "toks": [],
                              "calls": []}
            elif p[0] == "RANGE" and len(p) > 3:
                code = bytes.fromhex(p[3])
                rlin = int(p[1], 16)
                blk = block_start(rlin)
                segbase = blk & ~0xF
                in_ovl = rlin >= 0xA0000
                for ins in md.disasm(code, 0):
                    mn = ins.mnemonic
                    ops = split_ops(ins.op_str) if ins.op_str else []
                    ops = [re.sub(r"^(byte|word|dword|qword|tbyte) ptr ", "", o.strip()) for o in ops]
                    funcs[cur]["toks"].append(shape(mn, ops))
                    b = ins.bytes
                    if b[0] == 0xE8 and len(b) == 3:
                        rel = int.from_bytes(b[1:3], "little", signed=True)
                        off = (rlin - segbase + ins.address + 3 + rel) & 0xFFFF
                        funcs[cur]["calls"].append(segbase + off)
                    elif b[0] == 0x9A and len(b) == 5:
                        off = int.from_bytes(b[1:3], "little")
                        sg = int.from_bytes(b[3:5], "little") + (0x1000 if in_ovl else 0)
                        funcs[cur]["calls"].append(sg * 16 + off)
                    elif mn in ("call", "lcall"):
                        funcs[cur]["calls"].append(None)
    return funcs


def block_start(lin):
    import bisect
    i = bisect.bisect_right(BLOCKS, (lin, 1 << 40, "")) - 1
    return BLOCKS[i][0] if i >= 0 else 0


def stub_aliases(exe_path, overlays_path):
    """GOG: linear address of each overlay stub entry -> linear address of its overlay routine."""
    sys.path.insert(0, __import__("os").path.dirname(__file__))
    import fbov
    data = open(exe_path, "rb").read()
    alias = {}
    seg = 0xA000
    for s in fbov.stubs(data):
        for i, off in enumerate(s["entries"]):
            alias[0x10000 + s["image"] + 32 + i * 5] = seg * 16 + off
        seg += (s["codesize"] + 15) // 16
    return alias


def by_callers(old, new, match, found, exe_path, overlays_path):
    """Pass 6: a matched routine that makes the same number of calls in both builds calls the
    same routines in the same order. Pair unmatched callees that way, repeating until stable."""
    old_alias = {k: v["jmps"][0] for k, v in old.items()
                 if v["seg"].startswith("stub") and len(v["toks"]) == 1 and v["jmps"]}
    new_alias = stub_aliases(exe_path, overlays_path)
    by_lin = {v["linear"]: c for c, v in new.items()}
    added = {}
    used = {c for c, r, how in match.values()}
    while True:
        n0 = len(added)
        for k, (c, r, how) in list(match.items()):
            oc = [old_alias.get(x, x) for x in old[k]["calls"]]
            nc = [new_alias.get(x, x) for x in new[c]["calls"]]
            if len(oc) != len(nc):
                continue
            for a, b in zip(oc, nc):
                if a is None or b is None or a not in old or a in match or a in found:
                    continue
                cb = by_lin.get(b)
                if cb is None or cb not in new or cb in used:
                    continue
                rr = difflib.SequenceMatcher(None, old[a]["toks"], new[cb]["toks"], autojunk=False).ratio()
                match[a] = (cb, rr, "caller")
                added[a] = (cb, rr)
                used.add(cb)
        if len(added) == n0:
            break
    return added


def sweep(exe_path, overlays_path):
    """Linear-sweep token stream of the whole GOG code: main image, then every overlay.
    Returns (tokens, file offsets, ghidra linear addresses)."""
    import struct
    data = open(exe_path, "rb").read()
    last, pages = struct.unpack_from("<HH", data, 2)
    hdr = struct.unpack_from("<H", data, 8)[0] * 16
    end = pages * 512 - ((512 - last) if last else 0)
    regions = [(hdr, end, 0x10000)]  # Ghidra loads the image at 1000:0000
    seg = 0xA000
    for line in open(overlays_path):
        m = re.match(r"\s*\d+ stub@img \w+ code@file (\w+) size (\w+)", line)
        if m:
            fo, sz = int(m.group(1), 16), int(m.group(2), 16)
            regions.append((fo, fo + sz, seg * 16))
            seg += (sz + 15) // 16
    md = Cs(CS_ARCH_X86, CS_MODE_16)
    md.skipdata = True
    toks, offs, lins = [], [], []
    for lo, hi, base in regions:
        for ins in md.disasm(data[lo:hi], 0):
            if ins.mnemonic == ".byte":
                continue
            ops = split_ops(ins.op_str) if ins.op_str else []
            ops = [re.sub(r"^(byte|word|dword|qword|tbyte) ptr ", "", o.strip()) for o in ops]
            toks.append(shape(ins.mnemonic, ops))
            offs.append(lo + ins.address)
            lins.append(base + ins.address)
    return toks, offs, lins


def search_stream(old, match, stream, min_len=8):
    """Pass 3: find still-unmatched routines anywhere in the swept code."""
    toks, offs, lins = stream
    folded = fold(toks)  # positions shift only slightly; use the raw stream for addresses
    n = 5
    index = collections.defaultdict(list)
    for i in range(len(toks) - n):
        index[tuple(toks[i:i + n])].append(i)
    taken = set()
    found = {}
    for k, v in old.items():
        if k in match or v["seg"].startswith("stub") or len(v["toks"]) < min_len:
            continue
        t = v["toks"]
        # Vote in coarse bins: edits inside a long routine shift the offset a little.
        bin_size = max(16, len(t) // 4)
        votes = collections.Counter()
        lowest = {}
        for j in range(0, len(t) - n, max(1, (len(t) - n) // 60)):
            for i in index.get(tuple(t[j:j + n]), ())[:50]:
                b = (i - j) // bin_size
                votes[b] += 1
                lowest[b] = min(lowest.get(b, i - j), i - j)
        best = None
        for b, _ in votes.most_common(4):
            lo = max(0, lowest[b] - 8)
            win = toks[lo:lo + int(len(t) * 1.5) + 24]
            sm = difflib.SequenceMatcher(None, t, win, autojunk=False)
            blocks = [x for x in sm.get_matching_blocks() if x.size]
            if not blocks:
                continue
            matched = sum(x.size for x in blocks)
            span = blocks[-1].b + blocks[-1].size - (blocks[0].b - blocks[0].a)
            r = 2.0 * matched / (len(t) + max(len(t), span))
            start = lo + max(0, blocks[0].b - blocks[0].a)
            if best is None or r > best[0]:
                best = (min(r, 1.0), start)
        if best and best[0] >= 0.6 and best[1] not in taken:
            taken.add(best[1])
            found[k] = (best[1], best[0])
    return found


BLOCKS = []  # (start linear, end linear, name) from out/ghidra/blocks.txt


def load_blocks(path):
    import os
    p = os.path.join(os.path.dirname(path), "blocks.txt")
    for line in open(p):
        name, lo, hi = line.split()
        BLOCKS.append((int(lo, 16), int(hi, 16), name))
    BLOCKS.sort()


def block_of(lin):
    import bisect
    i = bisect.bisect_right(BLOCKS, (lin, 1 << 40, "")) - 1
    if i >= 0 and BLOCKS[i][0] <= lin <= BLOCKS[i][1]:
        return BLOCKS[i][2]
    return "?"


NEW_LIN = {}


def gseg(addr):
    """The Ghidra memory block of a GOG function: its real segment or overlay."""
    return block_of(NEW_LIN[addr])


def segment_pass(old, new, match, found, seg_of_found):
    """Each old segment became one GOG segment (the linker reordered segments between builds).
    Learn that from confident pairs (>= 0.9), drop weaker pairs that land elsewhere, then pair
    the rest only with unused GOG functions in the expected segment. Returns (dropped, added)."""
    votes = collections.defaultdict(collections.Counter)
    for k, (c, r, how) in match.items():
        if r >= 0.9:
            votes[old[k]["seg"]][gseg(c)] += 1
    for k, (i, r) in found.items():
        if r >= 0.9:
            votes[old[k]["seg"]][seg_of_found[k]] += 1
    home = {s: v.most_common(1)[0][0] for s, v in votes.items()}
    dropped = []
    for k in list(match):
        c, r, how = match[k]
        h = home.get(old[k]["seg"])
        if r < 0.9 and h and gseg(c) != h:
            dropped.append(k)
            del match[k]
    for k in list(found):
        h = home.get(old[k]["seg"])
        if found[k][1] < 0.9 and h and seg_of_found[k] != h:
            dropped.append(k)
            del found[k]
    used = {c for c, r, how in match.values()}
    by_seg = collections.defaultdict(list)
    for c in new:
        if c not in used:
            by_seg[gseg(c)].append(c)
    pending = []
    for k, v in old.items():
        if k in match or k in found or v["seg"].startswith("stub"):
            continue
        h = home.get(v["seg"])
        cands = by_seg.get(h, [])
        if not cands:
            continue
        t = v["toks"]
        scored = sorted(((difflib.SequenceMatcher(None, t, new[c]["toks"], autojunk=False).ratio(), c)
                         for c in cands), reverse=True)[:3]
        pending.append((scored[0][0], k, scored))
    pending.sort(reverse=True)
    added = {}
    taken = set()
    for r, k, scored in pending:
        for rr, c in scored:
            if c not in taken and rr >= 0.4:
                added[k] = (c, rr)
                taken.add(c)
                break
    return dropped, added, home


def grams(t, n=4):
    return {tuple(t[i:i + n]) for i in range(max(1, len(t) - n + 1))}


def main():
    load_blocks(sys.argv[2])
    old = parse_ida(sys.argv[1])
    new = parse_ghidra(sys.argv[2])
    out_path = sys.argv[3]
    for d in (old, new):
        for v in d.values():
            v["toks"] = fold(v["toks"])
    old = {k: v for k, v in old.items() if v["toks"]}
    new = {k: v for k, v in new.items() if v["toks"]}
    NEW_LIN.update({k: v["linear"] for k, v in new.items()})

    match = {}
    by_old = collections.defaultdict(list)
    by_new = collections.defaultdict(list)
    for k, v in old.items():
        by_old[tuple(v["toks"])].append(k)
    for k, v in new.items():
        by_new[tuple(v["toks"])].append(k)
    for t, ks in by_old.items():
        if len(ks) == 1 and len(by_new.get(t, [])) == 1:
            match[ks[0]] = (by_new[t][0], 1.0, "exact")
    # Identical bodies that occur several times: pair them in address order.
    for t, ks in by_old.items():
        ns = by_new.get(t, [])
        if len(ks) > 1 and len(ks) == len(ns):
            for a, b in zip(ks, ns):
                match[a] = (b, 1.0, "exact-dup")

    used = {v[0] for v in match.values()}
    index = collections.defaultdict(set)
    for k, v in new.items():
        if k not in used:
            for g in grams(v["toks"]):
                index[g].add(k)
    pending = []
    for k, v in old.items():
        if k in match:
            continue
        g = grams(v["toks"])
        score = collections.Counter()
        for x in g:
            for c in index.get(x, ()):
                score[c] += 1
        cands = []
        for c, s in score.most_common(8):
            r = difflib.SequenceMatcher(None, v["toks"], new[c]["toks"], autojunk=False).ratio()
            cands.append((r, c))
        cands.sort(reverse=True)
        if cands:
            pending.append((cands[0][0], k, cands))
    # Greedy, best similarity first, each new function used once.
    pending.sort(reverse=True)
    for r, k, cands in pending:
        for rr, c in cands:
            if c not in used and rr >= 0.5:
                match[k] = (c, rr, "similar")
                used.add(c)
                break

    found = {}
    if len(sys.argv) > 5:
        stream = sweep(sys.argv[4], sys.argv[5])
        found = search_stream(old, match, stream)
        toks, offs, lins = stream
    seg_of_found = {k: block_of(lins[i]) for k, (i, r) in found.items()}
    dropped, added, home = segment_pass(old, new, match, found, seg_of_found)
    for k, (c, r) in added.items():
        match[k] = (c, r, "segment")
    # Large routines that moved to another segment or overlay: compare with every unused function.
    used = {c for c, r, how in match.values()}
    free = [c for c in new if c not in used]
    pending = []
    for k, v in old.items():
        if k in match or k in found or v["seg"].startswith("stub") or len(v["toks"]) < 40:
            continue
        t = v["toks"]
        scored = []
        for c in free:
            nt = new[c]["toks"]
            if not 0.4 <= len(nt) / len(t) <= 2.5:
                continue
            sm = difflib.SequenceMatcher(None, t, nt, autojunk=False)
            if sm.quick_ratio() < 0.45:
                continue
            scored.append((sm.ratio(), c))
        scored.sort(reverse=True)
        if scored:
            pending.append((scored[0][0], k, scored[:3]))
    pending.sort(reverse=True)
    moved = 0
    for r, k, scored in pending:
        for rr, c in scored:
            if c not in used and rr >= 0.45:
                match[k] = (c, rr, "moved")
                used.add(c)
                moved += 1
                break
    print(f"large routines found in another segment: {moved}")
    if len(sys.argv) > 6:
        # Pairs confirmed by hand (running game, call chains) override everything else.
        by_lin = {v["linear"]: c for c, v in new.items()}
        n_conf = 0
        for line in open(sys.argv[6]):
            p = line.rstrip("\n").split("\t")
            if p[0] == "old_name" or len(p) < 2 or p[0] not in old:
                continue
            c = by_lin.get(int(p[1], 16))
            if c is None:
                print("confirmed pair has no Ghidra function:", p[0], p[1])
                continue
            for k2 in [k2 for k2, m in match.items() if m[0] == c]:
                del match[k2]
            found.pop(p[0], None)
            r = difflib.SequenceMatcher(None, old[p[0]]["toks"], new[c]["toks"], autojunk=False).ratio()
            match[p[0]] = (c, r, "confirmed")
            n_conf += 1
        print(f"confirmed by hand: {n_conf}")
    if len(sys.argv) > 5:
        via = by_callers(old, new, match, found, sys.argv[4], sys.argv[5])
        print(f"found through their callers: {len(via)}")
    print(f"segment check: dropped {len(dropped)} weak pairs in the wrong segment, added {len(added)}")

    with open(out_path, "w") as w:
        # gog_image: offset in the loaded main image (runtime = load segment*16 + it), blank for
        # overlays; gog_linear: Ghidra linear address (main image at 10000, overlays from A0000).
        w.write("old_name\told_seg\tgog_block\tgog_image\tgog_linear\tgog_file\tsimilarity\thow\told_len\tgog_len\n")

        def row(k, v, lin, fo, r, how, nlen):
            blk = block_of(lin)
            img = f"{lin - 0x10000:X}" if blk.startswith("CODE") else ""
            w.write(f"{k}\t{v['seg']}\t{blk}\t{img}\t{lin:X}\t{fo:X}\t{r:.3f}\t{how}\t{len(v['toks'])}\t{nlen}\n")

        for k, v in old.items():
            if k in match:
                c, r, how = match[k]
                n = new[c]
                row(k, v, n["linear"], n["file"], r, how, len(n["toks"]))
            elif k in found:
                i, r = found[k]
                row(k, v, lins[i], offs[i], r, "sweep", "")
            elif v["seg"].startswith("stub"):
                w.write(f"{k}\t{v['seg']}\t\t\t\t\t0\toverlay-stub\t{len(v['toks'])}\t\n")
            else:
                w.write(f"{k}\t{v['seg']}\t\t\t\t\t0\tunmatched\t{len(v['toks'])}\t\n")
    hows = collections.Counter(m[2] for m in match.values())
    hows["sweep"] = len(found)
    same = sum(1 for m in match.values() if m[1] == 1.0)
    stubs = sum(1 for k, v in old.items() if k not in match and k not in found and v["seg"].startswith("stub"))
    print(f"old routines {len(old)} ({stubs} overlay stubs, not code), gog functions {len(new)}")
    print(f"matched {len(match) + len(found)}: {dict(hows)}; identical {same}; "
          f"unmatched {len(old) - len(match) - len(found) - stubs}")
    buckets = collections.Counter()
    for m in list(match.values()) + [(0, r, 0) for _, r in found.values()]:
        buckets[min(9, int(m[1] * 10))] += 1
    print("similarity deciles:", dict(sorted(buckets.items())))


if __name__ == "__main__":
    main()
