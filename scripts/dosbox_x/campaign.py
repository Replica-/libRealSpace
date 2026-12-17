"""Play the original's campaign under DOSBox-X: new career, then missions won (or lost) by their mission flags, for
the screens between missions (start.py CAMPAIGN and bridge.py running; patched build).

    python -I campaign.py STEP [STEP ...]
STEP:
    new                  skip the intro, start a new career (smith / john / ace), take the truck to Strike Base
    fly:FLAG[=VALUE][@X,Y]  from the hub: Fly Mission (at X,Y, default 150,50), skip the briefing, take the jet as
                         loaded, set the mission flag once the flight runs (wins: MISN-1A 12, 1B 1, 1C 3, 2A 1,
                         3A 0, 3B 0), wait for the front end to come back
    go:X,Y               click, then wait until the screen holds still, ESC every 2 s meanwhile (skips
                         conversations and cutscenes); goslow:X,Y the same without ESC
    settle               wait until the screen holds still, ESC every 2 s meanwhile
    watch:SECONDS        screenshots every 2 s, no input (a cutscene as it plays)
Hot spots: campaign_check --dump-node N prints every scene's zones.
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


def still(limit, esc):
    """Wait (at most LIMIT s) until two screenshots 2 s apart barely differ; ESC first each time when ESC (skips
    conversations and cutscenes; a room ignores it)."""
    from PIL import Image, ImageChops, ImageStat
    end = time.time() + limit
    prev = None
    while time.time() < end:
        if esc:
            ui.key(0x01)
        time.sleep(2)
        p = look()
        if p and prev:
            a, b = (Image.open(x).convert("L").resize((160, 100)) for x in (prev, p))
            if ImageStat.Stat(ImageChops.difference(a, b)).mean[0] < 1.0:
                print("  still (%s)" % os.path.basename(p), flush=True)
                return p
        prev = p
    raise SystemExit("screen never settled within %d s (last %s)" % (limit, prev))


def go(arg, esc=True):
    """Wait for the room to settle, click, and click again until the screen changes (a click while the front end
    loads is lost), then wait for the next screen to settle."""
    from PIL import Image, ImageChops, ImageStat
    x, y = (int(v) for v in arg.split(",")[:2])
    room = still(240, esc)
    for attempt in range(6):
        ui.click(x, y)
        time.sleep(3)
        p = look()
        a, b = (Image.open(f).convert("L").resize((160, 100)) for f in (room, p))
        # the hover caption alone changes a little: a new screen changes a lot
        if ImageStat.Stat(ImageChops.difference(a, b)).mean[0] > 6.0:
            break
        print("  click lost, again", flush=True)
    else:
        raise SystemExit("click at %d,%d changed nothing" % (x, y))
    still(240, esc)


def fly(arg):
    flag, _, rest = arg.partition("@")
    flag, _, value = flag.partition("=")
    fx, fy = (int(v) for v in rest.split(",")) if rest else (150, 50)
    # the room first (after a flight the front end takes a while to load and a click then is lost)
    room = still(240, True)
    ui.click(fx, fy)
    # the briefing conversation and any cutscene (ESC skips them), then the loadout screen, which holds still: a
    # click on the jet takes off as loaded (Strike Base's loadout is also known by its picture)
    from PIL import Image, ImageChops, ImageStat
    end = time.time() + 300
    prev = None
    while True:
        if time.time() > end:
            raise SystemExit("no flight within 300 s")
        p = look()
        if screen_is(p, "cockpit"):
            print("  cockpit (%s)" % os.path.basename(p), flush=True)
            break
        steady = False
        if p and prev:
            a, b = (Image.open(x).convert("L").resize((160, 100)) for x in (prev, p))
            steady = ImageStat.Stat(ImageChops.difference(a, b)).mean[0] < 1.0
        if steady and ui.looks_like(p, room):
            print("  still the room: Fly Mission again (%s)" % os.path.basename(p), flush=True)
            ui.click(fx, fy)
            prev = None
            time.sleep(4)
            continue
        if screen_is(p, "loadout") or steady:
            print("  loadout? clicking the jet (%s)" % os.path.basename(p), flush=True)
            ui.click(160, 100)
            prev = None
            time.sleep(6)
            continue
        ui.key(0x01)
        prev = p
        time.sleep(3)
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
        elif what == "go":
            go(arg)
        elif what == "goslow":
            go(arg, esc=False)
        elif what == "settle":
            still(240, True)
        elif what == "watch":
            # record without input: a screenshot every 2 s for SECONDS (cutscenes, conversations as they play)
            end = time.time() + float(arg)
            while time.time() < end:
                look()
                time.sleep(2)
        elif what == "ui":
            ui.run(arg)
        else:
            raise SystemExit("unknown step " + step)


main()
