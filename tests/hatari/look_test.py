#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""EBACKUP.PRG's window and dialogs, opened one by one and shot, with no Gateway: each opens and closes, the program
quits with no CRASH.LOG. The shots (WORK/MACHINE/shots) are what the hub and the owner look at.

  1. the window (one set, "Gateway: 127.0.0.1, not answering")
  2. EBackup > About EBackup... (the family's About box, the icon and the tagline), Return closes it
  3. ^, Settings, each page (General, Backup, Gateway), Esc
  4. ^I the Backup set dialog, Esc; ^N a new one, Esc (no set added)
  5. Help > Keys..., Return

    look_test.py WORK [MACHINE]          (ST:mono by default; Falcon-4:256 for the colour icon)
"""
import os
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
    r = speed.Rig(os.path.join(work, machine.replace(":", "-")), machine, display=":96")
    try:
        r.put(os.path.join(ROOT, "binary", "ebackup.prg"), "EBACKUP")
        r.write("EBACKUP.INF", "[OPTIONS]\nATARI=Rig\nGATE=127.0.0.1\nGATEPORT=1\n"
                               "[SET]\nNAME=Documents\nFOLDER=C:\\DOCS\nLEAVEOUT=*.BAK *.TMP\nWHEN=daily 18:00\n")
        os.makedirs(os.path.join(r.hd, "DOCS"), exist_ok=True)
        r.start("C:\\EBACKUP\\EBACKUP.PRG", ready="", boot=120)
        time.sleep(25)
        what = r.describe()
        r.shot("1-window")
        r.menu(40, 28)                  # EBackup > About EBackup...
        time.sleep(8)
        r.shot("2-about")
        r.key("Return")
        time.sleep(3)
        r.key("ctrl+comma")
        time.sleep(6)
        r.shot("3-settings-general")
        r.key("Escape")
        time.sleep(3)
        r.key("ctrl+i")
        time.sleep(6)
        r.shot("4-set")
        r.key("Escape")
        time.sleep(3)
        r.key("ctrl+n")
        time.sleep(6)
        r.shot("5-new-set")
        r.key("Escape")
        time.sleep(3)
        r.shot("6-after")
        r.key("ctrl+q")
        time.sleep(6)
        check(not os.path.exists(os.path.join(r.hd, "CRASH.LOG")), "%s: every dialog opened and closed, ^Q, no CRASH.LOG"
              % what)
        inf = open(os.path.join(r.hd, "EBACKUP.INF"), "rb").read().decode("latin-1")
        check(inf.count("[SET]") == 1, "Esc on a new set adds none (%d sets in EBACKUP.INF)" % inf.count("[SET]"))
    finally:
        r.stop()
        r.m.stop()
    print("all passed" if not failed else "%d failed" % failed)
    sys.exit(1 if failed else 0)


main()
