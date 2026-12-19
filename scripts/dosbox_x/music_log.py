"""Log every call into GOG's front-end sound driver interface (OPTTEST.EXE, SCCD -g) with the DOSBox-X logging
breakpoint, with wall-clock arrival times so the log can be lined up with screenshots.

    python -I music_log.py SECONDS OUTFILE      (start.py CAMPAIGN and bridge.py running; run campaign.py meanwhile)

All of the game's AIL driver calls go through one dispatcher, image 31DC:040E (live 34AA:040E at load 02CE), AX =
function number (31DC:0C3D = 96h register sequence, 0C49 = 98h, 0C73 = 9Fh, 0C7F = ABh, 0C8B = AEh status, ...).
Each OUTFILE line: wall seconds, emulated ms, AX, then the 8 stack words above the return address.
"""
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bplog  # noqa: E402
import sc  # noqa: E402

seconds, out = float(sys.argv[1]), sys.argv[2]
sc.stop_v86()
print("bytes at 34AA:040E", sc.mem("34AA:040E", 6).hex(), flush=True)
bplog.open_log()
bid = bplog.add("34AA:040E", "IFN=AX,AE", "IFN=AX,AF", "M=SS:SP,20", resume=False)
sc.ex("RUN")
rd = bplog.Reader(from_start=True)
n = 0
end = time.time() + seconds
with open(out, "w") as f:
    while time.time() < end:
        for r in rd.lines():
            m = r["mem"][0] if r["mem"] else None
            words = struct.unpack("<10H", m[2][:20].ljust(20, b"\0")) if m else (0,) * 10
            f.write("%.3f\t%.1f\t%X\t%s\n" % (time.time(), r["t"], r["regs"]["EAX"] & 0xFFFF,
                                               " ".join("%04X" % w for w in words[2:])))
            n += 1
        f.flush()
        time.sleep(0.1)
bplog.delete(bid)
print("lines", n)
