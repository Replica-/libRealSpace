"""Borland VROOMM overlay layout of a DOS EXE (STRIKE.EXE).

The main image holds one stub segment per overlay. A stub starts with INT 3Fh (CD 3F) and
then: memswap dw, fileoff dd, codesize dw, relsize dw, nentries dw, prevstub dw,
workarea 16 bytes, then nentries entries of 5 bytes (CD 3F, offset dw, 0).
fileoff counts from the end of the 16-byte FBOV header ('FBOV', overlay size, segment table
offset, segment count) that follows the MZ image.

    python -I fbov.py STRIKE.EXE    prints image offset, file offset and size of every overlay
"""
import struct
import sys


def mz(data):
    last, pages = struct.unpack_from("<HH", data, 2)
    hdr = struct.unpack_from("<H", data, 8)[0] * 16
    end = pages * 512 - ((512 - last) if last else 0)
    return hdr, end


def stubs(data):
    """Yield dicts for each stub found on a paragraph boundary of the main image."""
    hdr, end = mz(data)
    if data[end:end + 4] != b"FBOV":
        raise SystemExit("no FBOV overlay header after the MZ image")
    for pos in range(hdr, end - 32, 16):
        if data[pos:pos + 2] != b"\xcd\x3f":
            continue
        memswap, fileoff, codesize, relsize, nentries, prevstub = struct.unpack_from("<HIHHHH", data, pos + 2)
        if not (0 < codesize <= 0x10000) or fileoff >= len(data) - end or nentries > 2000:
            continue
        entries = []
        ok = True
        for i in range(nentries):
            e = pos + 32 + i * 5
            if data[e:e + 2] != b"\xcd\x3f":
                ok = False
                break
            entries.append(struct.unpack_from("<H", data, e + 2)[0])
        if not ok:
            continue
        yield {"image": pos - hdr, "file": end + 16 + fileoff, "codesize": codesize,
               "relsize": relsize, "entries": entries}


if __name__ == "__main__":
    d = open(sys.argv[1], "rb").read()
    hdr, end = mz(d)
    total = 0
    for i, s in enumerate(stubs(d)):
        total += s["codesize"]
        print(f"{i:3} stub@img {s['image']:05X} code@file {s['file']:06X} size {s['codesize']:04X} entries {len(s['entries'])}")
    print(f"header {hdr:X}, image end {end:X}, overlay code total {total:X}")
