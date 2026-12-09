#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""The parallel run (ui/ebtwin.h): EBACKUP.PRG and EBACKUP.ACC side by side under FreeMiNT with XaAES on a
TT (common/tests/xaaes, make base there first), a set of 4 MB backed up by hand to C:\\BACKUP (no network).

  1. Back up now (^B) in EBackup: the accessory begins it ("asked by EBackup"), the program's status line
     follows its EB_STATE (a shot with the bar part way), and at the end the program says what the accessory
     sent; the files are in C:\\BACKUP\\DOCS\\LATEST\\C\\DOCS and EBACKUP.INF has the set's LAST=.
  2. Back up now, then Stop (Undo): the accessory stops ("stopped", EB_STATE 3) and the program says so.
  3. Back up now, then ^Q while it runs: the program quits, the accessory carries on to the end and writes
     LAST= itself.
Each a boot of its own; a shot at each step in WORK/N/shots; no CRASH.LOG.

    par_test.py WORK [EMUTOS.IMG]
"""
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
RUN = os.path.join(ROOT, "common", "tests", "xaaes", "run.py")
TOS = os.path.expanduser("~/.cache/aera/emutos-1.4/etos512us.img")

failed = 0


def check(ok, what):
    global failed
    print("%s %s" % ("ok  " if ok else "FAIL", what), flush=True)
    failed += not ok


def world(d):
    os.makedirs(os.path.join(d, "DOCS"))
    os.makedirs(os.path.join(d, "BACKUP"))
    for i in range(80):
        with open(os.path.join(d, "DOCS", "F%02d.TXT" % i), "wb") as f:
            f.write((b"line %d of a file\r\n" % i) * (2400 + 20 * i))
    with open(os.path.join(d, "EBACKUP.INF"), "w", newline="\r\n") as f:
        f.write("[OPTIONS]\nATARI=Rig\nNATFEATS=1\n[SET]\nNAME=Docs\nFOLDER=C:\\DOCS\nTO=C:\\BACKUP\n")
    shutil.copy(os.path.join(ROOT, "binary", "ebackup.acc"), os.path.join(d, "EBACKUP.ACC"))


def run(work, name, steps, tos):
    w = os.path.join(work, name)
    files = os.path.join(work, name + "-files")
    world(files)
    out = subprocess.run([sys.executable, RUN, w, tos, os.path.join(ROOT, "binary", "ebackup.prg"), "--machine",
                          "tt", "--copy", "DOCS", "BACKUP", "EBACKUP.INF", "EBACKUP.ACC", "--display", ":97",
                          "--wait", "40", "--steps", steps], cwd=files, capture_output=True, text=True)
    with open(os.path.join(w, "hatari.log"), errors="replace") as f:
        log = f.read()
    crash = [os.path.join(t, n) for t, _, ns in os.walk(os.path.join(w, "out")) for n in ns if n.upper() == "CRASH.LOG"]
    return out.returncode, log, w, crash


def inf_last(w):
    p = os.path.join(w, "out", "EBACKUP.INF")
    if not os.path.exists(p):
        return None
    m = re.search(r"LAST=(\d+)", open(p, errors="replace").read())
    return m and m.group(1)


def main():
    work = os.path.abspath(sys.argv[1])
    tos = sys.argv[2] if len(sys.argv) > 2 else TOS
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)

    rc, log, w, crash = run(work, "1-handed", "ctrl b; until EBACKUPACC begins 120; wait 4; shot; "
                            "until EBACKUP acc 400; wait 1; shot; wait 3", tos)
    check(rc == 0, "1: the steps came (%s)" % w)
    check("EBACKUPACC begins Docs (asked by EBackup)" in log, "1: the accessory began the program's Back up now")
    check("EBACKUP job backup" not in log, "1: the program didn't back it up itself")
    m = re.search(r"EBACKUP acc Docs st=2 files=(\d+) kb=(\d+)", log)
    check(m and m.group(1) == "80", "1: the program heard the end: 80 files (%s)" % (m and m.group(0)))
    latest = os.path.join(w, "out", "BACKUP", "DOCS", "LATEST", "C", "DOCS")
    n = len(os.listdir(latest)) if os.path.isdir(latest) else 0
    check(n == 80, "1: C:\\BACKUP\\DOCS\\LATEST\\C\\DOCS holds the 80 files (%d)" % n)
    check(inf_last(w), "1: EBACKUP.INF has LAST= (%s)" % inf_last(w))
    check(not crash, "1: no crash")

    rc, log, w, crash = run(work, "2-stop", "ctrl b; until EBACKUPACC begins 120; wait 3; shot; key 0x61; "
                            "until EBACKUP acc 120; wait 1; shot; wait 2", tos)
    check(rc == 0, "2: the steps came (%s)" % w)
    check("EBACKUP acc Docs st=3" in log, "2: Stop: the accessory stopped and the program heard it")
    check(re.search(r"EBACKUPACC job Docs r=-?\d+ error=\d+ .*stopped", log) is not None,
          "2: the accessory's last words: stopped")
    check(not inf_last(w), "2: no LAST= (stopped: still due)")
    check(not crash, "2: no crash")

    rc, log, w, crash = run(work, "3-quit", "ctrl b; until EBACKUPACC begins 120; wait 3; ctrl q; "
                            "until EBACKUP quit 60; until EBACKUPACC job 400; wait 3; shot; wait 2", tos)
    check(rc == 0, "3: the steps came (%s)" % w)
    check(re.search(r"EBACKUP quit\b", log) and "EBACKUPACC job Docs r=0" in log and
          log.index("EBACKUP quit") < log.index("EBACKUPACC job Docs r=0"),
          "3: the program quit mid-backup, the accessory carried on to the end")
    check(inf_last(w), "3: the accessory wrote LAST= itself (%s)" % inf_last(w))
    check(not crash, "3: no crash")

    print("all passed" if not failed else "%d failed" % failed)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
