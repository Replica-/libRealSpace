"""Debugger helpers for the original Strike Commander under DOSBox-X (see start.py). Needs bridge.py running.

    python -I sc.py PING | BREAK | "EXEC <debugger command>"

Reading memory (the rules that hold under Origin's JEMM extender):
  - the game runs in V86 mode; JEMM's own code runs in protected mode (CS=18h) and switches paging on and off.
  - stop with stop_v86() before reading: then seg:off is plain real-mode addressing. Stopped in JEMM's protected
    mode, seg:off is taken as a selector and reads other memory (selector 28h is NOT flat there).
  - JEMM pages linear A0000-BFFFF to RAM at 1A8000h (the game's back buffer). The visible VGA memory can only be
    read with paging off: stop_unpaged().
  - STRIKE's code and data: physical = offset in the GOG STRIKE.EXE load image + load segment * 16 (load segment =
    STRIKE's PSP + 10h, see strike_load()). doc/decomp/strike.asm is a different build (MD5 31D225FC..., GOG's
    is E0758932...). Its data addresses are image + 0D69h around 'Time Compression %dx' and word_70466, but its
    code addresses are not a fixed offset from the image (about +4890h in seg112, and sub_12FC9's bytes are not
    in the GOG EXE at all), so find a listing routine by its instruction bytes, not by address arithmetic.
  - memory breakpoints (BPM) don't fire reliably with core=auto; code breakpoints (BP seg:off) do.
"""
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
WORK = os.environ.get("DBX_WORK", os.path.join(os.path.dirname(os.path.dirname(HERE)), "out", "dosbox_x"))
PORT = int(os.environ.get("DBX_CMD_PORT", "5576"))
# The generic link helpers live with the patched DOSBox-X (shared with the X-COM Apocalypse tools).
DOSDBG = os.environ.get("DOSDBG", r"D:\development\dosbox-x-src\tools\dosdbg")
sys.path.insert(0, DOSDBG)
import client as _client  # noqa: E402

_client.configure(port=PORT, work=WORK)
from client import (DebuggerError, dbg, ex, regs, mem, phys, write, stop_v86, stop_unpaged,  # noqa: E402,F401
                    key)


def strike_load():
    """STRIKE.EXE's load segment (its PSP + 10h) from the DOS memory chain; call after stop_v86."""
    for line in ex("DOS MCBS"):
        m = re.match(r"\s+([0-9A-F]{4})\s+\d+\s+([0-9A-F]{4})\s+STRIKE", line)
        if m and int(m.group(1), 16) + 1 == int(m.group(2), 16):
            return int(m.group(2), 16) + 0x10
    return None


def data_delta():
    """physical - strike.asm data address, from the 'Time Compression %dx' string (IDA 70498h); after stop_v86."""
    low = mem("0:0", 0xA0000)
    return low.find(b"Time Compression %dx") - 0x70498


def frame_counter(delta):
    """word_70466, the game's frame counter."""
    return struct.unpack("<H", phys(0x70466 + delta, 2))[0]


if __name__ == "__main__":
    print("\n".join(dbg(" ".join(sys.argv[1:]))))
