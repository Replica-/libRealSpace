"""Disassemble 16-bit code of the stopped original game (capstone): python scripts/dosbox_x/disasm.py SEG:OFF LEN

Stops in V86 mode first (so SEG:OFF is a real-mode address), prints the registers, lets it run again.
(Not named dis.py: that would shadow Python's own dis module, which capstone imports.)
"""
import os
import sys

import capstone

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sc  # noqa: E402

addr, length = sys.argv[1], int(sys.argv[2], 16)
seg, off = [int(x, 16) for x in addr.split(":")]
sc.stop_v86()
code = sc.mem(addr, length)
print("CS EIP EAX EBX ECX EDX ESI EDI DS ES SS ESP EBP EFLAGS:",
      sc.ex("EV CS EIP EAX EBX ECX EDX ESI EDI DS ES SS ESP EBP EFLAGS")[-1])
sc.ex("RUN")
for ins in capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_16).disasm(code, off):
    print("%04x:%04x  %-20s %s %s" % (seg, ins.address, ins.bytes.hex(), ins.mnemonic, ins.op_str))
