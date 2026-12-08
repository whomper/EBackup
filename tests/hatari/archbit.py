#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""What TOS's own GEMDOS does with the archive bit (FA_ARCHIVE, 0x20).

EBackup copies a file whose archive bit is set, or whose date or size
differs from the last backup (decided 8 Dec 2026). This rig says which of
the two catches what on each TOS: build/archbit.prg (tests/atari/archbit.c),
started as C:\\ARCHBIT.PRG, works on A:, a real FAT floppy made with mtools,
since Hatari's emulated C: is the host's folder and keeps no archive bit
(its line is printed too, with --hd). Each step's line comes on the console.

    make build/archbit.prg && python3 tests/hatari/archbit.py WORK [MACHINE...] [--hd]

Machines: ST (TOS 1.04) and Falcon-4 (TOS 4.04) by default; STE (1.62),
TT (3.06), FireBee (EmuTOS) as well.

Measured 8 Dec 2026, every real TOS the same but for step 9: the bit is set
when a file is made and when one is written in place (Fopen mode 1 or 2),
not on a read or an open with no write; a rename keeps it as it was;
Fdatime sets it on 1.04, 1.62 and 3.06, not on 4.04. EmuTOS 1.4 does not set
it when a file opened write-only is written (step 5). The emulated C:
has it clear always.
"""
import os, shutil, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..", "..")
sys.path.insert(0, os.path.join(ROOT, "common", "tools"))
import machines  # noqa: E402

PRG = os.path.join(ROOT, "build", "archbit.prg")
# what every real TOS does; EmuTOS and the emulated drive differ as above
REAL = {"1 created": 1, "2 Fattrib cleared": 0, "3 opened to read": 0, "4 opened rw, appended": 1,
        "5 opened wo, overwritten": 1, "6 opened rw, no write": 0, "7 Fcreate over existing": 1,
        "8 renamed": 0, "10 Fattrib set": 1}


def run(work, spec, hd_drive):
    w = os.path.join(work, spec.replace(":", "-") + ("-hd" if hd_drive else ""))
    shutil.rmtree(w, ignore_errors=True)
    hd = os.path.join(w, "hd")
    os.makedirs(hd)
    prg = PRG
    if hd_drive:	# the same probe on C: (the emulated drive)
        data = open(PRG, "rb").read().replace(b"A:\\T1.TXT", b"C:\\T1.TXT").replace(b"A:\\T2.TXT", b"C:\\T2.TXT")
        prg = os.path.join(w, "archbit.prg")
        open(prg, "wb").write(data)
    shutil.copy(prg, os.path.join(hd, "ARCHBIT.PRG"))
    m = machines.Machine(spec, hd)
    args = ["hatari", "--fast-boot", "yes", "--natfeats", "yes", "--log-level", "warn"] + m.args() + \
           ["--auto", "C:\\ARCHBIT.PRG"]
    img = os.path.join(w, "a.st")
    subprocess.run(["mformat", "-i", img, "-f", "720", "-C", "::"], check=True, capture_output=True)
    if "--monitor" in args:	# with a floppy in A: a Falcon would start in ST low
        args[args.index("--monitor") + 1] = "mono"
    args += ["--disk-a", img]
    log = os.path.join(w, "hatari.log")
    p = subprocess.Popen(args, env=m.env(), stdout=open(log, "w"), stderr=subprocess.STDOUT)
    for _ in range(300):
        time.sleep(0.5)
        if any(l.startswith("ARCH done") for l in open(log, errors="replace")):
            break
    p.kill()
    p.wait()
    got = {}
    for l in open(log, errors="replace"):
        if l.startswith("ARCH ") and " attr " in l:
            got[l[5:l.index(" attr ")].strip()] = " SET" in l
    return m.describe(), got


def main():
    argv = [a for a in sys.argv[1:] if not a.startswith("--")]
    if not argv:
        sys.exit(__doc__)
    work, specs = os.path.abspath(argv[0]), argv[1:] or ["ST", "Falcon-4"]
    failed = 0
    for spec in specs:
        for hd_drive in ([False, True] if "--hd" in sys.argv else [False]):
            what, got = run(work, spec, hd_drive)
            print("on %s; %s" % (what, "the emulated C:" if hd_drive else "a FAT floppy in A:"))
            for k in sorted(got, key=lambda s: int(s.split()[0])):
                print("  %-28s %s" % (k, "SET" if got[k] else "clear"))
            if not got:
                print("FAIL no ARCH lines")
                failed += 1
            elif not hd_drive and "EmuTOS" not in what:
                bad = [k for k in REAL if got.get(k) != bool(REAL[k])]
                print(("FAIL differs from real TOS: " + ", ".join(bad)) if bad else "ok   as every real TOS")
                failed += bool(bad)
    print("passed" if not failed else "%d failed" % failed)
    sys.exit(1 if failed else 0)


main()
