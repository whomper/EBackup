#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""The accessory's folder test under FreeMiNT with XaAES on a TT (common/tests/xaaes, make base and make there
first), as the folder ask's fault was found on a tester's machine: EBACKUP.INF names a folder that is there, and
E-Backup's window must open at once, twice, with no question about the folder.

    mint_ask_test.py WORK [fat|ext2|aranym] [ACC]

fat:  FOLDER=C:\\EBACKUP, a folder of the boot disk (a FAT drive)
ext2: FOLDER=D:\\ebackup, a folder in lowercase on a second, case-sensitive disk (run.py --ext2), the tester's
      kind of drive (guidelines 6.6); the log is then read back from WORK/ext2
aranym: as fat, in ARAnyM (68040, EmuTOS 1.4, FreeMiNT + XaAES, fVDI; common/tests/aranym/run.py), where the
      disk's names are lowercase
ACC   the EBACKUP.ACC to try (binary/ebackup.acc by default): an earlier release fails it

It opens E-Backup from XaAES's menu (XaAES, Clients, E-Backup) twice (once in ARAnyM), and reads the accessory's log
(LOG=1): "the window opened" twice and no "EBackup's folder asked for".
"""
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
RUN = os.path.join(ROOT, "common", "tests", "xaaes", "run.py")
PRG = os.path.join(ROOT, "common", "tests", "xaaes", "build", "ICONTEST.PRG")   # make there: a program with a menu
TOS = os.path.expanduser("~/.cache/aera/emutos-1.4/etos512us.img")
OPEN = "move 44 8; wait 1; move 60 60; wait 1; move 64 92; wait 1; click 64 92; wait 5; shot; "
OPEN_ARA = "click 44 8; wait 2; click 60 60; wait 2; click 64 92; wait 6; shot; "
ARA = os.path.join(ROOT, "common", "tests", "aranym", "run.py")


def check(ok, what):
    print(("ok   " if ok else "FAIL ") + what, flush=True)
    return ok


def main():
    work = os.path.abspath(sys.argv[1])
    kind = sys.argv[2] if len(sys.argv) > 2 else "fat"
    acc = sys.argv[3] if len(sys.argv) > 3 else os.path.join(ROOT, "binary", "ebackup.acc")
    shutil.rmtree(work, ignore_errors=True)
    files = os.path.join(work, "files")
    os.makedirs(os.path.join(files, "DOCS"))
    os.makedirs(os.path.join(files, "BACKUP"))
    with open(os.path.join(files, "DOCS", "A.TXT"), "wb") as f:
        f.write(b"a\r\n")
    folder = "D:\\ebackup" if kind == "ext2" else "C:\\EBACKUP"
    with open(os.path.join(files, "EBACKUP.INF"), "w", newline="\r\n") as f:
        f.write("[OPTIONS]\nATARI=Rig\nNATFEATS=1\nLOG=1\nFOLDER=%s\n[SET]\nNAME=Docs\nFOLDER=C:\\DOCS\nWHEN=hand\n"
                "TO=C:\\BACKUP\n" % folder)
    shutil.copy(acc, os.path.join(files, "EBACKUP.ACC"))
    if kind == "aranym":
        args = [sys.executable, ARA, os.path.join(work, "w"), PRG, "--display", ":95", "--copy", "DOCS", "BACKUP",
                "EBACKUP", "EBACKUP.INF", "EBACKUP.ACC"]
        os.makedirs(os.path.join(files, "EBACKUP"))
        steps = "wait 1; " + OPEN_ARA + "key Return; wait 3"	# (once: XaAES's menu doesn't take a second round here)
        args += ["--wait", "90", "--steps", steps]
    else:
        args = [sys.executable, RUN, os.path.join(work, "w"), TOS, PRG, "--machine", "tt", "--display", ":96",
                "--copy", "DOCS", "BACKUP", "EBACKUP.INF", "EBACKUP.ACC"]
        if kind == "fat":
            os.makedirs(os.path.join(files, "EBACKUP"))
            args.append("EBACKUP")
        else:
            d2 = os.path.join(work, "d2")
            os.makedirs(os.path.join(d2, "ebackup"))
            args += ["--ext2", d2]
        # the window twice: its OK is Return
        steps = "wait 1; " + OPEN + "key 0x1c; wait 3; " + OPEN + "key 0x1c; wait 3"
        args += ["--wait", "70", "--steps", steps]
    out = subprocess.run(args, cwd=files, capture_output=True, text=True)
    w = os.path.join(work, "w")
    log = ""
    where = {"fat": ("out", "EBACKUP"), "ext2": ("ext2", "ebackup"), "aranym": ("out", "ebackup")}[kind]
    for base in (os.path.join(w, *where),):
        if os.path.isdir(base):
            for n in os.listdir(base):
                if n.lower() in ("ebackup.log",):
                    log += open(os.path.join(base, n), errors="replace").read()
    bad = 0
    bad += not check("EBACKACC -- the system multitasks; MiNT" in log, "%s: the accessory runs under MiNT (%s)" % (kind, RUN))
    want = 1 if kind == "aranym" else 2
    bad += not check(len(re.findall(r"EBACKACC -- the window opened", log)) == want,
                     "%s: the window opened %d time%s (%d)" % (kind, want, "s" if want > 1 else "",
                                                             len(re.findall(r"the window opened", log))))
    bad += not check("asked for" not in log, "%s: no question about EBackup's folder" % kind)
    print("all passed" if not bad else "%d failed" % bad)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
