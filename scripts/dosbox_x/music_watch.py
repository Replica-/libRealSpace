"""Sample GOG's combat-music inputs in the running original (MISN-n under scripts/dosbox_x).

    python -I music_watch.py SECONDS [PERIOD]

Every PERIOD seconds (default 3) it stops the game and prints: the latched frame events 1653 (an enemy AI think ran),
1654 (an enemy ground weapon updated), 165E (a gun site fires at the player), 165F (the player on an enemy's tail,
jink / pursuit), 1660 (enemy attack ticks); the selector's stored scan 38EC, the requested tune 38D1, the playing
tune 58FC, the tail threat 509A, the damage reference 38E1, the attack time 38E6, the frame counter 323D and the
player's position (km).
"""
import struct
import sys
import time

sys.path.insert(0, __import__("os").path.dirname(__import__("os").path.abspath(__file__)))
import sc  # noqa: E402

seconds = float(sys.argv[1])
period = float(sys.argv[2]) if len(sys.argv) > 2 else 3.0
sc.stop_v86()
ds = sc.strike_load() + 0x6C4C
sc.ex("RUN")
end = time.time() + seconds
print("  t   1653 1654 165E 165F 1660 | 38EC req  cur | 509A  38E1  38E6   323D | player km")
t0 = time.time()
while time.time() < end:
    time.sleep(period)
    sc.stop_v86()
    b = sc.mem("%X:1650" % ds, 0x12)
    f = lambda a: b[a - 0x1650]
    w = lambda a: struct.unpack("<H", sc.mem("%X:%X" % (ds, a), 2))[0]
    m38 = sc.mem("%X:38D0" % ds, 0x20)
    req = struct.unpack_from("<H", m38, 1)[0]
    e1, e6 = struct.unpack_from("<HH", m38, 0x11)[0], struct.unpack_from("<H", m38, 0x16)[0]
    ec = m38[0x1C]
    cur = sc.mem("%X:58FC" % ds, 1)[0]
    p = w(0x5092)
    pos = struct.unpack("<iii", sc.mem("%X:%X" % (ds, p + 0x12), 12)) if p else (0, 0, 0)
    print("%5.0f  %3d  %3d  %3d  %3d  %3d  | %3d  %3d %3d | %04X %5d %5d %6d | %.1f %.1f %.2f" % (
        time.time() - t0, f(0x1653), f(0x1654), f(0x165E), f(0x165F), f(0x1660), ec, req, cur, w(0x509A), e1, e6,
        w(0x323D), pos[0] / 256000, pos[1] / 256000, pos[2] / 256000), flush=True)
    sc.ex("RUN")
