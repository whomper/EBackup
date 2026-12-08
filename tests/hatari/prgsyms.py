#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""A TOS program with its ELF's text symbols put in, as a DRI symbol table with GST long names, for Hatari's
debugger ("symbols prg") and so for common/tests/speed/gemprof.py's breakpoints and profile.

    prgsyms.py ELF IN.PRG OUT.PRG

The table goes between the data and the relocations (PRG_ssize in the header says its length). Each symbol is
14 bytes: 8 of name, a type word (0xA200: defined, text; 0x0048 more: a GST long name, whose next 14 bytes go on
with it) and its address from the start of the text.
"""
import struct
import subprocess
import sys


def main():
    elf, src, out = sys.argv[1:4]
    nm = subprocess.run(["m68k-linux-gnu-nm", "-n", "--defined-only", elf], capture_output=True, text=True,
                        check=True).stdout
    syms = []
    for line in nm.splitlines():
        f = line.split()
        if len(f) == 3 and f[1] in "tT":
            syms.append((int(f[0], 16), f[2]))
    data = open(src, "rb").read()
    tlen, dlen, blen, slen = struct.unpack_from(">IIII", data, 2)
    if slen:
        sys.exit("prgsyms: %s has symbols already" % src)
    table = bytearray()
    for addr, name in syms:
        b = name.encode("latin-1")[:22]
        if len(b) <= 8:
            table += b.ljust(8, b"\0") + struct.pack(">HI", 0xA200, addr)
        else:
            table += b[:8] + struct.pack(">HI", 0xA248, addr) + b[8:].ljust(14, b"\0")
    head = bytearray(data[:28])
    struct.pack_into(">I", head, 14, len(table))
    cut = 28 + tlen + dlen
    open(out, "wb").write(bytes(head) + data[28:cut] + bytes(table) + data[cut:])


main()
