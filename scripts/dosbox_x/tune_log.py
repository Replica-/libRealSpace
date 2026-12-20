"""Log the front end's (OPTTEST.EXE, SCCD -g) music sequencer: tune requests and the moments a tune / link starts.

    python -I tune_log.py SECONDS OUTFILE     (start.py CAMPAIGN and bridge.py running; drive it with campaign.py)

OPTTEST's sequencer is image segment 1002 (live 12D0 at load 02CE): 1002:0009 = request tune (arg at SS:SP+4),
1002:0030 = its timer ISR, a state machine in DS:1D12 (1 playing, 2 link, 3 ...) with the requested tune in DS:1D13 and
the current one in DS:63BE (DS = 4EF3). Breakpoints: 12D0:0009 request, 12D0:00A3 a tune starts (state 0 -> 1),
12D0:00E5 a link starts (state -> 2). Each OUTFILE line: wall seconds, emulated seconds, kind, tune.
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
bplog.open_log()
kinds = {}
kinds[bplog.add("12D0:0009", "M=SS:SP,8", resume=False)] = "request"
kinds[bplog.add("12D0:00A3", "M=4EF3:63BE,1", resume=False)] = "start"
kinds[bplog.add("12D0:00E5", "M=4EF3:63BE,1", resume=False)] = "link"
kinds[bplog.add("12D0:01FE", "M=4EF3:1D13,1", resume=False)] = "switch"
sc.ex("RUN")
rd = bplog.Reader(from_start=True)
end = time.time() + seconds
with open(out, "w") as f:
    while time.time() < end:
        for r in rd.lines():
            m = r["mem"][0][2] if r["mem"] and r["mem"][0] else b""
            kind = kinds.get(r["id"], "?")
            tune = struct.unpack_from("<H", m, 4)[0] if kind == "request" and len(m) >= 6 else (m[0] if m else -1)
            f.write("%.3f\t%.2f\t%s\t%d\n" % (time.time(), r["t"] / 1000, kind, tune))
        f.flush()
        time.sleep(0.1)
for i in kinds:
    bplog.delete(i)
