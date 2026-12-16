"""Drive the original's menus under DOSBox-X (start.py CAMPAIGN, patched build with the debugger's MOUSE and
SCREENSHOT commands).

    python -I ui.py STEP [STEP ...]
STEP:
    click:X,Y      left click at X,Y of the 320x200 picture (the driver's x is doubled in mode 13h)
    rclick:X,Y     right click
    move:X,Y       pointer only
    key:CODE       press and release a set-1 scan code (hex), e.g. key:1C (Enter), key:01 (ESC)
    type:TEXT      letters, digits and spaces
    wait:SECONDS
    shot:FILE      screenshot (DOSBox-X's own, of the next frame: one short break, safe while the game loads)
    until:REF[,S]  wait (at most S seconds, default 120) until the screen looks like the PNG REF (a name without a
                   folder: out/campaign/screens/REF.png); exits 1 on timeout
Each step runs while the game keeps running. shot.py, which stops the CPU repeatedly until paging is off, can crash
the front end while it loads overlays (seen after a flown mission and on the hub's load); these steps never use it.
"""
import glob
import os
import shutil
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import sc  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(HERE))
SCREENS = os.path.join(ROOT, "out", "campaign", "screens")
WORK = os.environ.get("DBX_WORK", os.path.join(ROOT, "out", "dosbox_x"))

SCAN = {c: code for c, code in zip("1234567890", range(0x02, 0x0C))}
SCAN.update({c: code for c, code in zip("qwertyuiop", range(0x10, 0x1A))})
SCAN.update({c: code for c, code in zip("asdfghjkl", range(0x1E, 0x27))})
SCAN.update({c: code for c, code in zip("zxcvbnm", range(0x2C, 0x33))})
SCAN[" "] = 0x39


def key(code):
    sc.ex("OUTP 64 D2")
    sc.ex("OUTP 60 %X" % code)
    time.sleep(0.08)
    sc.ex("OUTP 64 D2")
    sc.ex("OUTP 60 %X" % (code | 0x80))
    time.sleep(0.08)


def mouse(x, y, buttons=0):
    sc.ex("MOUSE %d %d %d" % (x * 2, y, buttons))


def click(x, y, button=1):
    mouse(x, y, 0)
    time.sleep(0.15)
    mouse(x, y, button)
    time.sleep(0.15)
    mouse(x, y, 0)
    time.sleep(0.15)


def capture_dirs():
    dirs = [os.path.join(WORK, "capture")]
    if os.environ.get("DBX_CAPTURE"):
        dirs.append(os.environ["DBX_CAPTURE"])
    return dirs


def pngs():
    return {p for d in capture_dirs() for p in glob.glob(os.path.join(d, "*.png"))}


def shot(out):
    """DOSBox-X's raw screenshot of the next frame, moved to OUT; None if none came."""
    before = pngs()
    sc.ex("SCREENSHOT")
    for _ in range(40):
        time.sleep(0.1)
        new = pngs() - before
        if new:
            p = max(new, key=os.path.getmtime)
            time.sleep(0.2)  # the PNG may still be being written
            if os.path.dirname(os.path.abspath(out)):
                os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
            shutil.move(p, out)
            return out
    return None


def looks_like(path, ref):
    from PIL import Image, ImageChops, ImageStat
    a = Image.open(path).convert("L").resize((160, 100))
    b = Image.open(ref).convert("L").resize((160, 100))
    return ImageStat.Stat(ImageChops.difference(a, b)).mean[0] < 12


def until(arg):
    name, _, limit = arg.partition(",")
    ref = name if os.path.dirname(name) else os.path.join(SCREENS, name + ".png")
    end = time.time() + float(limit or 120)
    tmp = os.path.join(WORK, "until.png")
    while time.time() < end:
        if shot(tmp) and looks_like(tmp, ref):
            print("  %s reached" % name, flush=True)
            return
        time.sleep(1.0)
    raise SystemExit("until %s: timed out (last screen %s)" % (name, tmp))


def run(step):
    what, _, arg = step.partition(":")
    if what in ("click", "rclick", "move"):
        x, y = (int(v) for v in arg.split(","))
        if what == "move":
            mouse(x, y, 0)
        else:
            click(x, y, 1 if what == "click" else 2)
    elif what == "key":
        key(int(arg, 16))
    elif what == "type":
        for c in arg.lower():
            key(SCAN[c])
    elif what == "wait":
        time.sleep(float(arg))
    elif what == "shot":
        print("saved %s" % arg if shot(arg) else "no screenshot for %s" % arg, flush=True)
    elif what == "until":
        until(arg)
    else:
        raise SystemExit("unknown step " + step)


if __name__ == "__main__":
    for s in sys.argv[1:]:
        run(s)
