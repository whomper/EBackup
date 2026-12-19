#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""EBACKUP.ACC's speed rig (the guidelines' Speed), on common's (common/tests/speed/speed.py). The accessory
built with -DAES_PROFILE=20 (make OBJDIR=build/acc APPCF= build/acc/prof/EBACKUP.ACC) reports every stretch of
20 ms or more between its event calls. It runs its first backup (a set due at once, to a folder on the drive),
then this does what the user does: the Desk entry opens the window (the guidelines' accessory time), Back up now
starts the set (the key's own stretch, then the turns after it), the window closed.

    accspeed.py WORK [MACHINE] [ACC]     (ST:mono by default; Falcon-4:16 the other stock machine;
                                          ACC the accessory to measure, the profiled build by default)
"""
import os
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "common", "tests", "speed"))
sys.path.insert(0, os.path.join(ROOT, "common", "tools"))
import speed  # noqa: E402


def jobs(r):
    return [l for l in r.console().splitlines() if l.startswith("EBACKUPACC job ")]


def button(r, dx, dy):
    shot = r.shot("size")
    w, h = [int(v) for v in subprocess.run(["identify", "-format", "%w %h", shot], capture_output=True,
                                           text=True).stdout.split()[:2]]
    return w // 2 + dx, h // 2 + dy


def main():
    work = os.path.abspath(sys.argv[1])
    machine = sys.argv[2] if len(sys.argv) > 2 else "ST:mono"
    acc = os.path.abspath(sys.argv[3]) if len(sys.argv) > 3 else None
    if not acc:
        subprocess.run(["make", "-s", "-C", ROOT, "OBJDIR=build/acc", "APPCF=", "build/acc/prof/EBACKUP.ACC"],
                       check=True)
        acc = os.path.join(ROOT, "build", "acc", "prof", "EBACKUP.ACC")
    r = speed.Rig(os.path.join(work, machine.replace(":", "-")), machine, display=":96")
    rc = 1
    try:
        r.put(acc, "")
        os.rename(os.path.join(r.hd, os.path.basename(acc)), os.path.join(r.hd, "EBACKUP.ACC"))
        r.write("EBACKUP.INF", "[OPTIONS]\nATARI=Rig\nNATFEATS=1\nFOLDER=C:\\\n"
                               "[SET]\nNAME=Docs\nFOLDER=C:\\DOCS\nWHEN=every 1\nTO=C:\\BACKUP\n")
        docs = os.path.join(r.hd, "DOCS")
        os.makedirs(docs)
        os.makedirs(os.path.join(r.hd, "BACKUP"))
        for i in range(40):
            with open(os.path.join(docs, "F%02d.TXT" % i), "wb") as f:
                f.write(b"line %d\r\n" % i * (50 + 20 * i))
        r.start(boot=180)
        end = time.time() + 400
        while time.time() < end and not jobs(r):
            time.sleep(3)
        if not jobs(r):
            print("FAIL  the accessory's first backup never ended")
            return 1
        time.sleep(5)
        r.act("Desk entry: the window opened", speed.ACC, lambda: r.menu(20, 60))
        for i in range(0, 40, 3):
            with open(os.path.join(docs, "F%02d.TXT" % i), "ab") as f:
                f.write(b"changed\r\n")
        x, y = button(r, -92, 49)
        r.act("Back up now", speed.KEY, lambda: r.click(x, y), job=True, moving=True)
        end = time.time() + 200
        while time.time() < end and len(jobs(r)) < 2:
            time.sleep(3)
        time.sleep(3)
        r.act("the window closed (Return)", speed.WINDOW, lambda: r.key("Return"))
        rc = r.report()
    finally:
        r.stop()
        r.m.stop()
    return rc


if __name__ == "__main__":
    sys.exit(main())
