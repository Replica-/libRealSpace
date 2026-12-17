"""Set one mission flag of the original in flight (STRIKE.EXE), for runs that need a mission won or lost.

    python -I set_flag.py N [VALUE]       (VALUE default 1; MISN-1A: 12 wins, 13 fails)
    python -I set_flag.py exit CODE       end the flight with that exit code (3 = the player killed: midgame 33)

The exit code is GOG's byte DS:3701 (the listing's byte_706AF): the main loop (listing sub_53896) zeroes it when the
flight starts and runs while it stays 0; 1 normal end, 2 ejected, 3 killed, 4 abort, 6 restart.

The flag words (m2_flags.py) lie in the upper-memory window that JEMM maps per task: a stop in some other code reads
another mapping there (garbage), and a write then lands elsewhere. So it stops until the words read as the mission's
(the flag count matches and they are small), writes in that same stop and reads the word back.
"""
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402


def set_exit(code):
    for attempt in range(40):
        sc.stop_v86()
        try:
            ds = sc.strike_load() + 0x6C4C
            was = sc.mem("%X:3701" % ds, 1)[0]
            if was == 0:
                sc.ex("SM %X:3701 %02X" % (ds, code))
                back = sc.mem("%X:3701" % ds, 1)[0]
                print("exit code = %d (read back %d, try %d)" % (code, back, attempt + 1))
                return 0 if back == code else 1
            print("try %d: exit byte reads %d (not in flight?)" % (attempt + 1, was))
        except Exception as e:  # noqa: BLE001 - a stop outside STRIKE.EXE: try again
            print("try %d: %s" % (attempt + 1, e))
        finally:
            sc.ex("RUN")
        time.sleep(0.5)
    return 1


def main():
    if sys.argv[1] == "exit":
        return set_exit(int(sys.argv[2]))
    n = int(sys.argv[1])
    value = int(sys.argv[2]) if len(sys.argv) > 2 else 1
    for attempt in range(40):
        sc.stop_v86()
        try:
            ds = sc.strike_load() + 0x6C4C
            blk = struct.unpack("<H", sc.mem("%X:36F2" % ds, 2))[0]
            count = struct.unpack("<H", sc.mem("%X:%X" % (ds, blk + 0x48), 2))[0]
            off, seg = struct.unpack("<HH", sc.mem("%X:%X" % (ds, blk + 0x4A), 4))
            if 0 < count < 64 and n < count:
                words = struct.unpack("<%dH" % count, sc.mem("%X:%X" % (seg, off), 2 * count))
                if all(w < 0x400 for w in words):
                    sc.ex("SM %X:%X %s" % (seg, off + 2 * n, " ".join("%02X" % b for b in struct.pack("<H", value))))
                    back = struct.unpack("<H", sc.mem("%X:%X" % (seg, off + 2 * n), 2))[0]
                    print("flag %d = %d (was %d, read back %d, try %d)" % (n, value, words[n], back, attempt + 1))
                    return 0 if back == value else 1
        except Exception as e:  # noqa: BLE001 - a stop outside STRIKE.EXE: try again
            print("try %d: %s" % (attempt + 1, e))
        finally:
            sc.ex("RUN")
        time.sleep(0.5)
    print("no stop with the flag words mapped")
    return 1


sys.exit(main())
