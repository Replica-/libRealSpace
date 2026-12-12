"""Save states of the original under DOSBox-X, by name (needs the patched DOSBox-X build, see start.py, and bridge.py).

    python -I states.py save NAME     save the whole machine to out/dosbox_x/states/NAME.sav
    python -I states.py load NAME     put it back (the game carries on from there)
    python -I states.py list

A state holds everything (memory, CPU, timers, the game's own clock), so a retry starts at the same frame each time:
save once just before the part to measure (e.g. 'misn5a_tu20' when the TU-20s come in), then load it for every run
instead of flying the mission again. The state belongs to the DOSBox-X build and machine settings that saved it
(start.py's conf); load it into an instance started the same way. Breakpoints are not part of a state: set them
again after a load.

The commands are the patched debugger's SAVESTATE / LOADSTATE (D:/development/dosbox-x-src, src/debug/debug.cpp).
The debugger upper-cases its command lines, so file names come out in capitals (no harm on Windows).
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import sc  # noqa: E402

STATES = os.path.join(os.path.dirname(os.path.dirname(HERE)), "out", "dosbox_x", "states")


def path_of(name):
    return os.path.join(STATES, name + ".sav")


def save(name):
    os.makedirs(STATES, exist_ok=True)
    out = sc.dbg("EXEC SAVESTATE " + path_of(name), timeout=60)
    return out


def load(name):
    p = path_of(name)
    if not os.path.exists(p):
        raise FileNotFoundError(p)
    return sc.dbg("EXEC LOADSTATE " + p, timeout=60)


def names():
    if not os.path.isdir(STATES):
        return []
    return sorted(f[:-4] for f in os.listdir(STATES) if f.lower().endswith(".sav"))


def main():
    if len(sys.argv) < 2 or sys.argv[1] not in ("save", "load", "list"):
        print(__doc__)
        return 2
    what = sys.argv[1]
    if what == "list":
        for n in names():
            print("%-30s %6d KB" % (n, os.path.getsize(path_of(n)) // 1024))
        return 0
    if len(sys.argv) < 3:
        print("states.py %s NAME" % what)
        return 2
    out = (save if what == "save" else load)(sys.argv[2])
    print("\n".join(out[1:]) if len(out) > 1 else "\n".join(out))
    return 0


if __name__ == "__main__":
    sys.exit(main())
