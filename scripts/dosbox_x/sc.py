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
import socket
import struct
import sys
import time
import threading

HERE = os.path.dirname(os.path.abspath(__file__))
WORK = os.environ.get("DBX_WORK", os.path.join(os.path.dirname(os.path.dirname(HERE)), "out", "dosbox_x"))
PORT = int(os.environ.get("DBX_CMD_PORT", "5576"))
_command_lock = threading.RLock()


class DebuggerError(RuntimeError):
    """A debugger command failed or the DOSBox-X bridge disconnected."""


def dbg(cmd, timeout=30):
    # MEMDUMPBIN always writes MEMDUMP.BIN. Serialize requests so another
    # local script cannot replace the file between command and read.
    with _command_lock:
        try:
            with socket.create_connection(("127.0.0.1", PORT), timeout=timeout) as s:
                s.settimeout(timeout + 5)
                s.sendall(("@%g %s\n" % (timeout, cmd)).encode("latin-1"))
                data = bytearray()
                while True:
                    chunk = s.recv(65536)
                    if not chunk:
                        break
                    data.extend(chunk)
        except OSError as e:
            raise DebuggerError("debugger bridge failed during %r: %s" % (cmd, e)) from e
        lines = data.decode("latin-1").splitlines()
        if not lines or lines[0].startswith("ERR"):
            raise DebuggerError("debugger command %r failed: %s" % (cmd, " | ".join(lines)))
        return lines


def ex(cmd):
    return dbg("EXEC " + cmd)


def regs(names):
    """EV of several registers, as ints: regs("CS EIP")."""
    return [int(x, 16) for x in ex("EV " + names)[-1].split()]


def mem(addr, length):
    """Read emulated memory at 'seg:off' (MEMDUMPBIN into DOSBox-X's working folder; stop the emulation first)."""
    path = os.path.join(WORK, "MEMDUMP.BIN")
    with _command_lock:
        if os.path.exists(path):
            os.remove(path)  # MEMDUMPBIN does not overwrite
        ex("MEMDUMPBIN %s %X MEMDUMP.BIN" % (addr, length))
        for _ in range(50):
            if os.path.exists(path) and os.path.getsize(path) >= length:
                break
            time.sleep(0.1)
        else:
            raise DebuggerError("MEMDUMPBIN %s %X did not produce %d bytes" % (addr, length, length))
        with open(path, "rb") as f:
            data = f.read(length)
        if len(data) != length:
            raise DebuggerError("MEMDUMPBIN %s returned %d of %d bytes" % (addr, len(data), length))
        return data


def phys(addr, length):
    """Read below 1 MB at a physical address (after stop_v86)."""
    return mem("%X:%X" % (addr >> 4, addr & 15), length)


def _stop(want, tries):
    for _ in range(tries):
        dbg("BREAK")
        fl, cr0 = regs("EFLAGS CR0")
        if want(fl, cr0):
            return True
        ex("RUN")
        time.sleep(0.02)
    return False


def stop_v86(tries=100):
    """Stop the emulation inside the game (V86 or real mode), where seg:off reads are right."""
    return _stop(lambda fl, cr0: bool(fl & 0x20000) or not cr0 & 1, tries)


def stop_unpaged(tries=400):
    """Stop in V86/real mode with paging off, where A000:0 is the visible VGA memory (takes a few seconds)."""
    return _stop(lambda fl, cr0: (bool(fl & 0x20000) or not cr0 & 1) and not cr0 & 0x80000000, tries)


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


def key(code, hold=0.15):
    """Press and release a key by set-1 scan code (8042 command D2h raises IRQ 1 like a real key).
    The emulation must be running."""
    ex("OUTP 64 D2")
    ex("OUTP 60 %02X" % code)
    time.sleep(hold)
    ex("OUTP 64 D2")
    ex("OUTP 60 %02X" % (code | 0x80))


if __name__ == "__main__":
    print("\n".join(dbg(" ".join(sys.argv[1:]))))
