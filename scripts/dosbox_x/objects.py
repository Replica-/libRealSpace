"""List the original's world objects (GOG STRIKE.EXE) from its data segment.

Objects are near pointers in DS (image segment 6C4C + load segment): +0 vtable word, +2 next object in a list,
position int32 24.8 at +12h/+16h/+1Ah (x east, y north, z up; the remake shows (x, z, -y)).
The game rebuilds its object lists every frame, so a stop often lands in the middle of that; instead this scans
DS for the vtables of the object kinds below. Freed objects keep their vtable word, so a dead object can show.
The player object is DS:[5092h].

    python -I objects.py [DUMP_PREFIX]   live (stops the game for a moment), or from dump_ds.py's PREFIX_6c4c.bin
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

PLAYER_PTR = 0x5092
KINDS = {  # vtable word -> kind (MISN-1A)
    0x25F6: "plane",
    0x23C6: "ground",
    0x2A3C: "base",
    0x2B54: "runway",
}
_cache = {}


def read_ds():
    import sc
    sc.stop_v86()
    try:
        if "load" not in _cache:
            _cache["load"] = sc.strike_load()
            if _cache["load"] is None:
                raise sc.DebuggerError("could not find STRIKE.EXE in the DOS memory chain")
            _cache["delta"] = sc.data_delta()
        frame = sc.frame_counter(_cache["delta"])
        # One dump instead of four reduces debugger traffic during scans.
        data = sc.mem("%X:0" % (_cache["load"] + 0x6C4C), 0x10000)
        return data, frame
    finally:
        # A failed dump or bridge reset must not strand the emulator at BREAK.
        sc.ex("RUN")


def objects(a, kinds=KINDS):
    """([(pointer, vtable, kind, x, y, z)] in the game's axes and units, player pointer)."""
    rows = []
    for p in range(0x100, 0xFFC0, 2):
        vt = struct.unpack_from("<H", a, p)[0]
        if vt not in kinds:
            continue
        x, y, z = (v / 256.0 for v in struct.unpack_from("<iii", a, p + 0x12))
        if not (abs(x) < 400000 and abs(y) < 400000 and -1000 < z < 100000):
            continue
        if x == 0 and y == 0 and z == 0:
            continue
        rows.append((p, vt, kinds[vt], x, y, z))
    return rows, struct.unpack_from("<H", a, PLAYER_PTR)[0]


def main():
    if len(sys.argv) > 1:
        a = open(sys.argv[1] + "_6c4c.bin", "rb").read()
        frame = -1
    else:
        a, frame = read_ds()
    rows, player = objects(a)
    print("frame %d, %d objects, player DS:%04X" % (frame, len(rows), player))
    for p, vt, kind, x, y, z in rows:
        print("DS:%04X %-6s vt %04X  remake (%.1f, %.1f, %.1f)%s" % (
            p, kind, vt, x, z, -y, "  PLAYER" if p == player else ""))


if __name__ == "__main__":
    main()
