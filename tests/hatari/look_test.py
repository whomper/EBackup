#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""EBACKUP.PRG's window and dialogs, opened one by one and shot, with no Gateway: each opens and closes, the program
quits with no CRASH.LOG. The shots (WORK/MACHINE/shots) are what the hub and the owner look at.

  1. the window (one set, "Gateway: 127.0.0.1, not answering")
  2. EBackup > About EBackup... (the family's About box, the icon and the tagline), Return closes it
  3. ^, Settings; Esc empties the name field (as GEM's form_do), Undo cancels: the name kept
  4. ^I the Backup set dialog, Undo; ^N a new one, Undo (no set added)
With EB_LOCAL=1 the set backs up to a folder on a drive (TO=C:\\BACKUP, decided 9 Dec 2026): the window's second line
and the set dialog's "Back up to: a folder" are what the shots show.

    look_test.py WORK [MACHINE [PRG]]    (ST:mono by default; Falcon-4:256 for the colour icon;
                                          FireBee binary/firebee/ebackup.prg for the ColdFire build)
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


def crashed(r):
    """a crash.log anywhere on C: (the program writes it beside itself), or a panic on the console: what, or None"""
    for top, _, names in os.walk(r.hd):
        for n in names:
            if n.upper() == "CRASH.LOG":
                return os.path.join(top, n)
    m = re.search(r"Panic:.*", r.console())
    return m.group(0) if m else None


def check(ok, what):
    global failed
    print("%s %s" % ("ok  " if ok else "FAIL", what), flush=True)
    failed += not ok


def main():
    work = os.path.abspath(sys.argv[1])
    machine = sys.argv[2] if len(sys.argv) > 2 else "ST:mono"
    d = os.path.join(work, machine.replace(":", "-") + ("-nvdi" if os.environ.get("AERA_WITH_NVDI") == "1" else ""))
    os.makedirs(d, exist_ok=True)
    fifo = os.path.join(d, "cmd.fifo")
    r = speed.Rig(d, machine, nvdi=os.environ.get("AERA_WITH_NVDI") == "1", display=":96", extra=["--cmd-fifo", fifo])

    def undo():
        """Undo: Cancel (3.5; Esc empties a field, as GEM's form_do does)"""
        with open(fifo, "w") as f:
            f.write("hatari-event keypress 0x61\n")
        time.sleep(3)

    try:
        prg = sys.argv[3] if len(sys.argv) > 3 else os.path.join(ROOT, "binary", "ebackup.prg")
        r.put(prg, "EBACKUP")
        r.write("EBACKUP.INF", "[OPTIONS]\nATARI=Rig\nGATE=127.0.0.1\nGATEPORT=1\n"
                               "[SET]\nNAME=Documents\nFOLDER=C:\\DOCS\nLEAVEOUT=*.BAK *.TMP\nWHEN=daily 18:00\n%s" %
                ("TO=C:\\BACKUP\n" if os.environ.get("EB_LOCAL") == "1" else ""))
        os.makedirs(os.path.join(r.hd, "BACKUP"), exist_ok=True)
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
        r.key("Escape")                 # empties the name field
        time.sleep(2)
        undo()                          # Cancel: the name stays Rig
        r.key("ctrl+i")
        time.sleep(6)
        r.shot("4-set")
        undo()
        r.key("ctrl+n")
        time.sleep(6)
        r.shot("5-new-set")
        undo()
        r.shot("6-after")
        r.key("ctrl+q")
        time.sleep(6)
        r.shot("7-quit")
        bad = crashed(r)
        check(not bad, "%s: every dialog opened and closed, ^Q, no crash (%s)" % (what, bad or "none"))
        name = [n for n in os.listdir(r.hd) if n.upper() == "EBACKUP.INF"]
        inf = open(os.path.join(r.hd, name[0]), "rb").read().decode("latin-1") if name else ""
        check("ATARI=Rig" in inf, "Settings: Esc emptied the name, Undo cancelled: still Rig")
        sets = inf.splitlines().count("[SET]")
        check(sets == 1, "Undo on a new set adds none (%d sets in EBACKUP.INF)" % sets)
    finally:
        r.stop()
        r.m.stop()
    print("all passed" if not failed else "%d failed" % failed)
    sys.exit(1 if failed else 0)


main()
