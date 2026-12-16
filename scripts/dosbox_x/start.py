"""Run the original Strike Commander (GOG CD edition) under DOSBox-X with its debugger, headless and silent.

    python -I scripts/dosbox_x/bridge.py          (leave running; the debugger's link)
    python scripts/dosbox_x/start.py [MISN-1A]     (prints DOSBox-X's pid; flight starts ~20-30 s later)
    python scripts/dosbox_x/start.py CAMPAIGN      (the whole game, SCCD -g as shipped: menus by bridge MOUSE / keys)

Then use sc.py / shot.py / stack.py / disasm.py in this folder; states.py saves and loads whole-machine states by
name, bplog.py sets breakpoints that log and keep running (both need the patched build, see EXE).
    python scripts/dosbox_x/start.py --stop       (stops the instance started with this WORK's sc.conf, no other:
                                                   other projects run their own DOSBox-X)
The link helpers, the bridge and the headless launcher are shared with the X-COM Apocalypse tools
(D:/development/dosbox-x-src/tools/dosdbg, DOSDBG to point elsewhere).

Like scripts/run_original.ps1, it copies the small game files (not the CD image) to out/dosbox_x/game and patches
that copy of the loader (SCCD.EXE) to start STRIKE.EXE straight into the mission. The DOSBox-X settings that
matter, each found by a failing run:
  exepack = none       DOSBox-X unpacks EXEPACK files itself (default 'unpack'); SCCD loads its extender
                       JEMM.OVL (EXEPACK'd) as an overlay (int 21h 4B03) and runs the unpacker stub itself, which
                       then wrecks the already unpacked image -> jump into zeros, invalid opcodes.
  core = auto          with core = normal the game stalls after its first frame (frame counter stays 1).
  sblaster irq 5       the game's SC.CFG has -ds25 (Sound Blaster 220h, IRQ 5); DOSBox-X's default IRQ 7 gives
                       "Strike Commander cannot locate the sound card(s)".
  kernel/shell in UMB, minimum mcb segment 100, minimum mcb free 1: STRIKE's PSP at 02BE (GOG DOSBox 0.74: 02C5)
                       instead of 0987. Not needed to run, but keeps the layout close to the GOG one.
  no 'log console'     it also silences the debugger output the bridge relies on.
  mcp_server = 5575    the debugger link (bridge.py command port 5576). The X-COM setup uses 5555/5556.
Audio is pulled by SDL's "disk" driver into NUL (silent, nothing opened).
"""
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
DOSDBG = os.environ.get("DOSDBG", r"D:\development\dosbox-x-src\tools\dosdbg")
sys.path.insert(0, DOSDBG)
import launch  # noqa: E402  (the shared headless launcher)
# The patched build (D:/development/dosbox-x-src = github.com/Replica-/dosbox-x branch dosdbg, a fork of
# joncampbell123/dosbox-x; dosbox-x-debugger.patch here is its diff against upstream 2026.12.01; tag
# dosbox-x-v2026.12.01 plus save states and logging breakpoints
# in src/debug/debug.cpp: SAVESTATE / LOADSTATE / BPLOG, see states.py and bplog.py) when it is there, else the
# stock 2026.12.01 build. DBX_EXE picks another.
PATCHED_EXE = r"D:\development\dosbox-x-src\bin\x64\Release\dosbox-x.exe"
STOCK_EXE = r"D:\development\dosbox-x\app\bin\x64\Release\dosbox-x.exe"
EXE = os.environ.get("DBX_EXE", PATCHED_EXE if os.path.exists(PATCHED_EXE) else STOCK_EXE)
GAME_DIR = r"D:\Games\Strike Commander"
# DBX_WORK / DBX_PORT (and DBX_CMD_PORT for bridge.py and sc.py) let a second instance run alongside the first
# (normpath: a mount path with forward slashes made the game fail with "Runtime overlay error")
WORK = os.path.normpath(os.environ.get("DBX_WORK", os.path.join(REPO, "out", "dosbox_x")))
GAME = os.path.join(WORK, "game")
PORT = int(os.environ.get("DBX_PORT", "5575"))
# DBX_CYCLES: CPU speed. At 25000 (the default) the original flies at ~25.6 frames a second, the frame step DS:322F
# = 10/256 s that the remake's fixed simulation tick copies; lower values give fewer, longer frames (18000: 16-21).
CYCLES = int(os.environ.get("DBX_CYCLES", "25000"))
# DBX_CORE=normal: memory breakpoints (BPM) fire reliably, but the game stalls after its first frame; good for
# catching what the mission load writes.
CORE = os.environ.get("DBX_CORE", "auto")

SKIP_EXT = {".pdf", ".ico", ".lnk", ".hashdb", ".info", ".script"}


def copy_game(mission):
    os.makedirs(GAME, exist_ok=True)
    for name in os.listdir(GAME_DIR):
        src = os.path.join(GAME_DIR, name)
        low = name.lower()
        if (not os.path.isfile(src) or low == "sc.dat" or os.path.splitext(low)[1] in SKIP_EXT
                or low.startswith("unins") or low.startswith("goggame")):
            continue
        shutil.copy2(src, os.path.join(GAME, name))
    # CAMPAIGN: the loader as shipped (SCCD -g: the front end, then each mission's STRIKE.EXE and back), driven with
    # the debugger's MOUSE command (patched build) and keys
    if mission.upper() == "CAMPAIGN":
        # a new career each time: no saves or mission files from the last run (they enable CONTINUE GAME)
        for name in os.listdir(GAME):
            low = name.lower()
            if low.endswith((".tmp", ".sav")) or low in ("misn2op.iff", "op2misn.iff"):
                os.remove(os.path.join(GAME, name))
        return
    # SCCD -g starts "opttest.exe " with the tail "Fugitive    sc.cfg "; make it start strike.exe with
    # "sc.cfg <mission>" (STRIKE.EXE's main flies the last plain argument), as run_original.ps1 does
    path = os.path.join(GAME, "SCCD.EXE")
    data = bytearray(open(path, "rb").read())
    old = b"\x14Fugitive    sc.cfg \r"
    # Tactical Operations missions (MISN-A1 .. MISN-G3: a letter after the dash) need SCTO1.CFG's archives
    # (tobigtre.tre / tovoclst.tre instead of bigtre.tre / voclist.tre). STRIKE.EXE always opens sc.cfg, whatever
    # its command line says (DOSBox-X's file log, 2026-12-16), so the copy's SC.CFG gets SCTO1.CFG's content.
    # (only MISN- names: GAUNTLET's 6th letter made it a TO mission, and STRIKE.EXE exited at once)
    if mission.upper().startswith("MISN-") and len(mission) > 5 and mission[5].isalpha():
        shutil.copy2(os.path.join(GAME_DIR, "SCTO1.CFG"), os.path.join(GAME, "SC.CFG"))
    new = b"\x14" + ("sc.cfg " + mission).ljust(19)[:19].encode("ascii") + b"\r"
    at = data.find(old)
    assert at >= 0, "STRIKE command tail not found in the loader copy"
    data[at:at + len(old)] = new
    at = data.find(b"opttest.exe ")
    assert at >= 0, "front end name not found in the loader copy"
    # SC_PROGRAM: another program in the 12-byte slot (topttst1.exe, the Tactical Operations game, fits exactly);
    # not DBX_EXE, which the shared launcher reads as the DOSBox-X executable
    data[at:at + 12] = os.environ.get("SC_PROGRAM", "strike.exe").encode("ascii").ljust(12, b"\0")[:12]
    open(path, "wb").write(bytes(data))


CONF = r"""[sdl]
output = surface
[dosbox]
machine = svga_s3
memsize = 16
mcp_server = {port}
[cpu]
core = {core}
cputype = auto
cycles = fixed {cycles}
[dos]
xms = true
ems = true
umb = true
exepack = none
shellhigh = true
kernel allocation in umb = true
minimum mcb segment = 100
minimum mcb free = 1
[mixer]
nosound = false
[sblaster]
sbtype = sb16
sbbase = 220
irq = 5
dma = 1
hdma = 5
[midi]
mpu401 = intelligent
mididevice = none
[joystick]
joysticktype = none
[log]
logfile = {log}
{logextra}
[capture]
captures = {captures}
[autoexec]
mount c "{game}"
imgmount d "{cd}" -t iso -fs iso
c:
if not exist C:\TURKEY.PAK copy D:\*.PAK C:\ > NUL
{run}
"""


def main():
    if sys.argv[1:2] == ["--stop"]:
        pids = launch.stop(os.path.join(WORK, "sc.conf"))
        print("stopped %s" % (" ".join(map(str, pids)) or "nothing"))
        return
    mission = sys.argv[1] if len(sys.argv) > 1 else "MISN-1A"
    copy_game(mission)
    log = os.path.join(WORK, "dosbox.log")
    if os.path.exists(log):
        os.remove(log)
    conf = os.path.join(WORK, "sc.conf")
    with open(conf, "w", encoding="ascii") as f:
        # DBX_CAPTURE=DIR: record the whole run (DOSBox-X's AVI, ZMBV video and PCM sound) into DIR, by DX-CAPTURE
        captures = os.environ.get("DBX_CAPTURE", "")
        run = "DX-CAPTURE /V /A SCCD.EXE -g" if captures else "SCCD.EXE -g"
        if captures:
            os.makedirs(captures, exist_ok=True)
        f.write(CONF.format(port=PORT, log=log, game=GAME, cd=os.path.join(GAME_DIR, "SC.dat"), cycles=CYCLES, core=CORE,
                            captures=captures or os.path.join(WORK, "capture"), run=run,
                            # SC_DOSLOG=1: DOSBox-X logs file opens, program starts / exits and int 21h calls
                            logextra="files = true\nexec = true\nint21 = true" if os.environ.get("SC_DOSLOG") else ""))
    # Headless (no game window, no sound, the debugger's console hidden) by the shared launcher, see
    # dosdbg/launch.py. DBX_VISIBLE=1 shows them. DOSBox-X runs in WORK, so MEMDUMPBIN files and the link's own
    # log (control.log) land there.
    p = launch.start(EXE, conf, WORK, visible=os.environ.get("DBX_VISIBLE", "") not in ("", "0"))
    print(p.pid)


main()
