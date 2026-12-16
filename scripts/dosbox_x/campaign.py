"""Play the original's campaign under DOSBox-X: new career, then missions won (or lost) by their mission flags, for
the screens between missions (start.py CAMPAIGN and bridge.py running; patched build).

    python -I campaign.py STEP [STEP ...]
STEP:
    new                  skip the intro, start a new career (smith / john / ace), take the truck to Strike Base
    fly:FLAG[=VALUE]     from the hub: Fly Mission, skip the briefing, take the jet as loaded, set the mission flag
                         once the flight runs (MISN-1A 12, 1B 1, 1C 3 win), wait for the front end to come back
    ui:STEP              a ui.py step (click:X,Y, key:CODE, until:REF, shot:FILE, wait:S...)
Reference screens are out/campaign/screens/*.png (main_menu, license, truck, departure, hub, stern, loadout,
cockpit); screenshots of each wait go to out/campaign/run/.
"""
import os
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import ui  # noqa: E402

RUN = os.path.join(ui.ROOT, "out", "campaign", "run")
COUNT = [0]


def look():
    COUNT[0] += 1
    path = os.path.join(RUN, "s%04d.png" % COUNT[0])
    return path if ui.shot(path) else None


def screen_is(path, name):
    if path is None:
        return False
    ref = os.path.join(ui.SCREENS, name + ".png")
    if name != "cockpit":
        return ui.looks_like(path, ref)
    # any flight: the instrument panel (lower half), whatever the outside view
    from PIL import Image, ImageChops, ImageStat
    a, b = (Image.open(p).convert("L").resize((160, 100)).crop((0, 55, 160, 100)) for p in (path, ref))
    return ImageStat.Stat(ImageChops.difference(a, b)).mean[0] < 12


def wait_for(names, limit, poke=None, every=3.0):
    """Screenshot every EVERY s until one of NAMES shows; POKE() between looks (e.g. ESC to skip a scene)."""
    end = time.time() + limit
    while time.time() < end:
        p = look()
        for n in names:
            if screen_is(p, n):
                print("  %s (%s)" % (n, os.path.basename(p)), flush=True)
                return n
        if poke:
            poke()
        time.sleep(every)
    raise SystemExit("none of %s within %d s (last %s)" % (names, limit, p))


def new_career():
    wait_for(["main_menu"], 180, poke=lambda: ui.key(0x01))
    ui.click(160, 75)
    wait_for(["license"], 30)
    for part in ("smith", "john", "ace"):
        ui.run("type:" + part)
        ui.key(0x1C)
        time.sleep(1)
    wait_for(["truck"], 60)
    ui.click(160, 75)
    wait_for(["departure"], 60)
    ui.click(160, 100)
    wait_for(["hub"], 180)


def fly(arg):
    flag, _, value = arg.partition("=")
    ui.click(150, 50)
    # the briefing conversation (ESC skips it), then the loadout screen: the jet takes off as loaded
    seen = wait_for(["loadout", "cockpit"], 180, poke=lambda: ui.key(0x01), every=4.0)
    if seen == "loadout":
        ui.click(160, 100)
        wait_for(["cockpit"], 180)
    time.sleep(8)
    out = subprocess.run([sys.executable, "-I", os.path.join(HERE, "set_flag.py"), flag, value or "1"],
                         capture_output=True, text=True)
    print("  " + out.stdout.strip(), flush=True)
    if out.returncode != 0:
        raise SystemExit("flag not set")
    # back in the front end: the flight's last picture stops matching the cockpit, then whatever comes
    end = time.time() + 120
    while time.time() < end and screen_is(look(), "cockpit"):
        time.sleep(3)
    print("  flight over (%s)" % ("yes" if time.time() < end else "timed out"), flush=True)


def main():
    os.makedirs(RUN, exist_ok=True)
    for step in sys.argv[1:]:
        print(step, time.strftime("%H:%M:%S"), flush=True)
        what, _, arg = step.partition(":")
        if what == "new":
            new_career()
        elif what == "fly":
            fly(arg)
        elif what == "ui":
            ui.run(arg)
        else:
            raise SystemExit("unknown step " + step)


main()
