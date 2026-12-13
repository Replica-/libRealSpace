"""The DOSBox-X debugger bridge for Strike Commander: the shared one (dosdbg/bridge.py, kept with the patched
DOSBox-X in D:/development/dosbox-x-src/tools/dosdbg, also used for X-COM Apocalypse) on Strike Commander's ports.

    python -I bridge.py          (leave running; DOSBox-X connects on 5575, scripts on 5576)

Ports: DBX_PORT / DBX_CMD_PORT (default 5575 / 5576, not X-COM's 5555 / 5556). Events, and every link connect and
drop with its reason, go to events.log in this folder. DOSBox-X's side of the link logs to out/dosbox_x/control.log.
"""
import os
import runpy
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
DOSDBG = os.environ.get("DOSDBG", r"D:\development\dosbox-x-src\tools\dosdbg")

if __name__ == "__main__":
    sys.argv = [os.path.join(DOSDBG, "bridge.py"),
                "--dosbox-port", os.environ.get("DBX_PORT", "5575"),
                "--cmd-port", os.environ.get("DBX_CMD_PORT", "5576"),
                "--events", os.path.join(HERE, "events.log")] + sys.argv[1:]
    runpy.run_path(sys.argv[0], run_name="__main__")
