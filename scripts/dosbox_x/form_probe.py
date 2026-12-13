"""The formation guidance's numbers in the running original, frame by frame (GOG 1911:17f2, the remake's
SCAIBrain::formationGuidance). Breaks at 1911:21a8 (live CS = load + 0911h), the return point after 17f2 sets the
wingman's span (vtable +40h) and before it sets its velocity (vtable +50h), and reads 17f2's locals:

    [bp-8]   step (leader velocity x 322F, plus the catch-up, minus the correction), 24.8 m
    [bp-14h] distance to the slot          [bp-3Ah] correction (step x 25/256 or 76/256)
    [bp-23h] slot behind the nose (>160 deg)   [bp-6Ah] slot offset (17cd:108f), world axes
    [bp-82h] leader velocity x 322F        [bp-8Eh] the velocity about to be set (motion x 322B)

Only calls for the wingman object WING (DS pointer, e.g. 9F72) are logged. The game must be flying already (fly
with m3_watch.py, or start this after its keys).

    python -I form_probe.py WING SAMPLES [OUT]
"""
import math
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402


def v3(b, off):
    return [v / 256.0 for v in struct.unpack_from("<iii", b, off)]


def length(v):
    return math.sqrt(sum(c * c for c in v))


def main():
    wing, samples = int(sys.argv[1], 16), int(sys.argv[2])
    out = open(sys.argv[3], "w") if len(sys.argv) > 3 else None
    sc.stop_v86()
    load = sc.strike_load()
    delta = sc.data_delta()
    ds = load + 0x6C4C
    cs, ip = load + 0x0911, 0x21A8

    def arm():
        sc.ex("BP %04X:%04X" % (cs, ip))
        sc.ex("RUN")

    sc.ex("BPDEL *")
    arm()
    got, t0, last = 0, time.time(), None
    while got < samples and time.time() - t0 < 120:
        time.sleep(0.05)
        r = sc.regs("CS EIP")
        if (r[0], r[1] & 0xFFFF) != (cs, ip) or r != sc.regs("CS EIP"):
            continue
        ss, bp = sc.regs("SS EBP")
        bp &= 0xFFFF
        frame = sc.mem("%X:%X" % (ss, bp - 0xC0), 0xCC)  # frame[0xC0 + k] = [bp + k], up to [bp+0Bh]

        def at(k, fmt="<i"):
            return struct.unpack_from(fmt, frame, 0xC0 + k)[0]

        p_off, p_seg = at(6, "<H"), at(8, "<H")
        pil = sc.mem("%X:%X" % (p_seg, p_off), 0x200)
        wobj, lobj = struct.unpack_from("<H", pil, 0xD2)[0], struct.unpack_from("<H", pil, 0x132)[0]
        if wobj == wing:
            g = sc.mem("%X:3228" % ds, 0x10)
            g322b, g322f = struct.unpack_from("<i", g, 3)[0], struct.unpack_from("<i", g, 7)[0]
            wo, lo = sc.mem("%X:%X" % (ds, wobj), 0x60), sc.mem("%X:%X" % (ds, lobj), 0x60)
            wpos, lpos = v3(wo, 0x12), v3(lo, 0x12)
            lblk = struct.unpack_from("<H", lo, 0x51)[0]
            wblk = struct.unpack_from("<H", wo, 0x51)[0]
            lvel = v3(sc.mem("%X:%X" % (ds, lblk), 0x14), 8)
            wvel = v3(sc.mem("%X:%X" % (ds, wblk), 0x14), 8)
            f = sc.frame_counter(delta)
            offset = [at(-0x6A + 4 * i) / 256.0 for i in range(3)]
            lead_step = [at(-0x82 + 4 * i) / 256.0 for i in range(3)]
            newvel = [at(-0x8E + 4 * i) / 256.0 for i in range(3)]
            to_slot = [lpos[i] + offset[i] - wpos[i] for i in range(3)]
            line = ("frame %d 322B %.3f 322F %d/256 | step %.3f slotdist %.1f (|to slot| %.1f) corr %.3f behind %d "
                    "| lead step %.3f |lead vel| %.2f -> x322F %.3f | new vel %.2f, wing vel now %.2f | offset "
                    "(%.0f %.0f %.0f)") % (
                f, g322b / 256.0, g322f, at(-8) / 256.0, at(-0x14) / 256.0, length(to_slot), at(-0x3A) / 256.0,
                frame[0xC0 - 0x23], length(lead_step), length(lvel), length(lvel) * g322f / 256.0, length(newvel),
                length(wvel), *offset)
            # the noses 17f2 read (vtable +3Ch -> +0Ch: leader [bp-52h], own [bp-5Eh]), the correction vector
            # (toward x corr, [bp-76h]) and the mean of the 32-entry nose history (pilot +157h far, 12 bytes each)
            lnose = [at(-0x52 + 4 * i) / 256.0 for i in range(3)]
            wnose = [at(-0x5E + 4 * i) / 256.0 for i in range(3)]
            corrv = [at(-0x76 + 4 * i) / 256.0 for i in range(3)]
            h_off, h_seg = struct.unpack_from("<HH", pil, 0x157)
            hist = sc.mem("%X:%X" % (h_seg, h_off), 32 * 12)
            mean = [sum(struct.unpack_from("<i", hist, 12 * k + 4 * i)[0] for k in range(32)) / 32 / 256.0
                    for i in range(3)]
            motion = [newvel[i] * 256.0 / g322b for i in range(3)]
            along = sum(corrv[i] * mean[i] for i in range(3)) / max(1e-6, length(mean))
            line += (" | |lead nose| %.4f |own nose| %.4f |mean nose| %.4f |motion| %.3f corr along nose %.3f"
                     % (length(lnose), length(wnose), length(mean), length(motion), along))
            # the vectors themselves (x east, y north, z up), and where the wingman sits against the slot
            line += " | lead nose (%.4f %.4f %.4f) corr vec (%.3f %.3f %.3f) to slot (%.1f %.1f %.1f)" % (
                *lnose, *corrv, *to_slot)
            if last is not None and f > last[0]:
                moved_l = math.dist(lpos, last[1]) / (f - last[0])
                moved_w = math.dist(wpos, last[2]) / (f - last[0])
                line += " | moved/frame lead %.3f wing %.3f" % (moved_l, moved_w)
            last = (f, lpos, wpos)
            print(line, flush=True)
            if out:
                out.write(line + "\n")
                out.flush()
            got += 1
        sc.ex("BPDEL *")
        sc.ex("RUN")
        time.sleep(0.01)
        sc.stop_v86()
        arm()
    sc.stop_v86()
    sc.ex("BPDEL *")
    sc.ex("RUN")


if __name__ == "__main__":
    main()
