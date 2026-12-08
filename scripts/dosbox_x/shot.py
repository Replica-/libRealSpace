"""Screenshot of the original Strike Commander under DOSBox-X (320x200 mode 13h), through the debugger.

    python scripts/dosbox_x/shot.py out.png [--stay]

Stops where paging is off (JEMM maps linear A0000 to the game's back buffer otherwise), reads the DAC palette and
A000:0, saves a PNG and lets the emulation run again (unless --stay).
"""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402


def main():
    out = sys.argv[1]
    if not sc.stop_unpaged():
        print("no stop with paging off; the picture may be the back buffer")
    pal = []
    for line in sc.ex("VGA DACPAL"):
        m = re.match(r"([0-9a-f]{2}): (.*)", line)
        if m:
            for v in re.findall(r"[0-9a-f]{6}", m.group(2)):
                pal.append(tuple(int(v[i:i + 2], 16) for i in (0, 2, 4)))
    pal = (pal[-256:] + [(0, 0, 0)] * 256)[:256]
    scale = 4 if max(max(c) for c in pal) <= 0x3F else 1
    data = sc.mem("A000:0", 64000)
    if "--stay" not in sys.argv:
        sc.ex("RUN")
    from PIL import Image
    img = Image.frombytes("P", (320, 200), data)
    img.putpalette([min(255, x * scale) for c in pal for x in c])
    img.convert("RGB").save(out)
    print("saved", out)


main()
