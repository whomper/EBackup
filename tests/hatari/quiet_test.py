#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""EBACKUP.PRG with NatFeats off (the gate's boot without them): nothing on the emulator's console, so the
program's own log says how it went. EBACKUP.INF has LOG=1 and no NATFEATS; the program starts, ^D asks a
Gateway that isn't there (its alert, Return), and ^Q quits. Then EBACKUP.LOG (beside the program) must have the
start and every step of the quit to "settings saved", and there is no crash.log anywhere on C: and no panic.

    quiet_test.py WORK [MACHINE]          (ST:mono by default; AERA_WITH_NVDI=1 with NVDI)
"""
import os
import re
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "common", "tests", "speed"))
sys.path.insert(0, os.path.join(ROOT, "common", "tools"))
import speed  # noqa: E402

failed = 0


def check(ok, what):
    global failed
    print("%s %s" % ("ok  " if ok else "FAIL", what), flush=True)
    failed += not ok


def main():
    work = os.path.abspath(sys.argv[1])
    machine = sys.argv[2] if len(sys.argv) > 2 else "ST:mono"
    nvdi = os.environ.get("AERA_WITH_NVDI") == "1"
    r = speed.Rig(os.path.join(work, machine.replace(":", "-") + ("-nvdi" if nvdi else "")), machine, nvdi=nvdi,
                  display=":94")
    try:
        r.put(os.path.join(ROOT, "binary", "ebackup.prg"), "EBACKUP")
        r.write("EBACKUP.INF", "[OPTIONS]\nATARI=Quiet\nGATE=127.0.0.1\nGATEPORT=1\nLOG=1\n"
                               "[SET]\nNAME=Documents\nFOLDER=C:\\DOCS\nWHEN=hand\n")
        os.makedirs(os.path.join(r.hd, "DOCS"), exist_ok=True)
        with open(os.path.join(r.hd, "DOCS", "A.TXT"), "wb") as f:
            f.write(b"a file\r\n")
        r.start("C:\\EBACKUP\\EBACKUP.PRG", ready="", boot=180)
        time.sleep(25)
        what = r.describe()
        r.shot("1-started")
        r.key("ctrl+d")
        time.sleep(15)
        r.shot("2-no-gateway")
        r.key("Return")
        time.sleep(4)
        r.key("ctrl+q")
        time.sleep(8)
        r.shot("3-quit")
        con = r.console()
        check("EBACKUP " not in con, "%s: NatFeats off, nothing from EBackup on the console" % what)
        logs = [os.path.join(d, n) for d, _, ns in os.walk(r.hd) for n in ns if n.upper() == "EBACKUP.LOG"]
        text = open(logs[0], errors="replace").read() if logs else ""
        check(bool(logs), "EBACKUP.LOG written (%s)" % (logs[0] if logs else "none"))
        steps = re.findall(r"quit: ([^\r\n]*)", text)
        check("settings saved" in steps, "the quit's steps in it, to its last: %s" % steps)
        crashes = [os.path.join(d, n) for d, _, ns in os.walk(r.hd) for n in ns if n.upper() == "CRASH.LOG"]
        panic = re.search(r"Panic:.*", con)
        check(not crashes and not panic, "no crash (%s)" % (crashes or (panic.group(0) if panic else "none")))
    finally:
        r.stop()
    print("all passed" if not failed else "%d failed" % failed)
    sys.exit(1 if failed else 0)


main()
