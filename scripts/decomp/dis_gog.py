"""Disassemble code of GOG's STRIKE.EXE main image (16-bit, capstone), for bytes Ghidra left undecoded (jump
tables, code after them). SEG is the Ghidra segment (image at 1000h; the live CS under scripts/dosbox_x is
load + SEG - 1000h). An optional word table can be dumped after the code.

    python -I dis_gog.py SEG:OFF LEN_HEX [TABLE_OFF_HEX COUNT]       e.g. dis_gog.py 13fc:025f 80 030e 7
"""
import struct
import sys

import capstone

EXE = "D:/Games/Strike Commander/STRIKE.EXE"


def main():
    exe = open(EXE, "rb").read()
    hdr = struct.unpack_from("<H", exe, 8)[0] * 16
    seg, off = [int(x, 16) for x in sys.argv[1].split(":")]
    length = int(sys.argv[2], 16)
    base = hdr + (seg - 0x1000) * 16
    code = exe[base + off: base + off + length]
    for ins in capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_16).disasm(code, off):
        print("%04x:%04x  %-16s %s %s" % (seg, ins.address, ins.bytes.hex(), ins.mnemonic, ins.op_str))
    if len(sys.argv) > 4:
        t, n = int(sys.argv[3], 16), int(sys.argv[4])
        print("table %04x:" % t, [hex(struct.unpack_from("<H", exe, base + t + 2 * i)[0]) for i in range(n)])


if __name__ == "__main__":
    main()
