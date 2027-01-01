#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""EBACKUP.ACC, "E-Backup": the schedule run by the accessory (phase 2), on its own.

EBACKUP.ACC in C:\\ with a set backed up to a folder on the drive (C:\\BACKUP, so no network), every 1 hour,
never backed up (so due at once), NATFEATS=1 for its console lines ("EBACKUPACC ...").

  1. Booted to the desktop, nothing touched: a minute after boot (the family's quiet start) the accessory
     backs the set up on its own, in its background slices; its files are in C:\\BACKUP\\DOCS\\LATEST, and
     EBACKUP.INF has the set's LAST= (the schedule counts from it, the program's too).
  2. Not again: an hour has not passed (two minutes more, no second backup).
  3. Its window from the Desk menu ("  E-Backup"): the last backup and the next (shot); Back up now there starts
     the backup and the window stays (the Now line and its bar, then the last backup again); OK closes it.
     Open EBackup is never greyed (it says where the program isn't). Options > Write a log (LOG=1): the
     accessory writes EBACKUP.LOG, its lines named EBACKACC: its start, the backups it made and the window.
  4. Booted again with EBACKUP.PRG started (Hatari's --auto) and the set due again: the program backs it up
     (it keeps the sets' times while it runs) and the accessory stands aside (twin.c); ^Q, and a minute on
     the accessory backs nothing up (it read the program's LAST= again).
  5. On a 1 MB ST (ST-1) the accessory takes nothing and backs nothing up (guidelines 2.1).
  6. The second boot (the gate's row 6): the first boot's disk again, the set due and a file changed: the
     accessory takes the memory it measured (ACCMEMKB=) and backs up the one file.
A shot after each step in WORK/MACHINE/shots; no CRASH.LOG.

    acc_test.py WORK [MACHINE] [--nvdi]   (ST:mono by default; the gate: ST-2:mono, Falcon:16 --nvdi)
"""
import os
import re
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "common", "tests", "speed"))
sys.path.insert(0, os.path.join(ROOT, "common", "tools"))
import speed  # noqa: E402

failed = 0


# EB_ACC: another EBACKUP.ACC to try (an earlier release, to see a case fail on it)
ACCFILE = os.environ.get("EB_ACC") or os.path.join(ROOT, "binary", "ebackup.acc")

def check(ok, what):
    global failed
    print("%s %s" % ("ok  " if ok else "FAIL", what), flush=True)
    failed += not ok


def crashed(r):
    for top, _, names in os.walk(r.hd):
        for n in names:
            if n.upper() == "CRASH.LOG":
                return os.path.join(top, n)
    m = re.search(r"Panic:.*|Bus Error|Address Error", r.console())
    return m.group(0) if m else None


def world(r):
    r.put(ACCFILE)
    r.write("EBACKUP.INF", "[OPTIONS]\nATARI=Rig\nNATFEATS=1\nLOG=1\nFOLDER=C:\\\n"
                           "[SET]\nNAME=Docs\nFOLDER=C:\\DOCS\nWHEN=every 1\nTO=C:\\BACKUP\n")
    docs = os.path.join(r.hd, "DOCS")
    os.makedirs(docs)
    os.makedirs(os.path.join(r.hd, "BACKUP"))
    for i in range(12):
        with open(os.path.join(docs, "F%02d.TXT" % i), "wb") as f:
            f.write(b"line %d\r\n" % i * (50 + 20 * i))


def logtext(r):
    for n in os.listdir(r.hd):
        if n.lower() == "ebackup.log":
            return open(os.path.join(r.hd, n), "rb").read().decode("latin-1")
    return ""


def button(r, dx, dy):
    """a button of the window, a dialog centred on the screen (340 x 128 pixels), by its place in it"""
    shot = r.shot("size")
    w, h = [int(v) for v in subprocess.run(["identify", "-format", "%w %h", shot], capture_output=True,
                                           text=True).stdout.split()[:2]]
    return w // 2 + dx, h // 2 + dy


def jobs(r):
    return [l for l in r.console().splitlines() if l.startswith("EBACKUPACC job ")]


def second_boot(work, machine, nvdi, first):
    """the gate's row 6: booted again from the first boot's disk (its EBACKUP.INF with the ACCMEMKB= the accessory
    measured, the backup it made), the set due again and one file changed: the accessory takes the memory it
    measured and backs up the one file"""
    inf = [n for n in os.listdir(first) if n.upper() == "EBACKUP.INF"]
    text = open(os.path.join(first, inf[0]), "rb").read().decode("latin-1") if inf else ""
    m = re.search(r"ACCMEMKB=(\d+)", text)
    check(m is not None, "first boot: the accessory wrote the memory it measured (%s)" % (m and m.group(0)))
    r = speed.Rig(os.path.join(work, machine.replace(":", "-") + "-again"), machine, nvdi=nvdi, display=":94")
    try:
        r.put(ACCFILE)
        for d in ("DOCS", "BACKUP"):
            shutil.copytree(os.path.join(first, d), os.path.join(r.hd, d))
        with open(os.path.join(r.hd, "DOCS", "F03.TXT"), "ab") as f:
            f.write(b"changed\r\n")
        r.write("EBACKUP.INF", re.sub(r"LAST=[^\r\n]*", "LAST=2026-01-01 00:00", text).replace("\r\n", "\n"))
        r.start(boot=180)
        end = time.time() + 300
        while time.time() < end and not jobs(r):
            time.sleep(3)
        got = jobs(r)
        r.shot("5-second-boot")
        check(bool(got) and " r=0 " in got[0] and " sent=1 " in got[0],
              "%s, second boot: the accessory backed up the one changed file (%s)"
              % (r.describe(), got[0] if got else "none"))
        bad = crashed(r)
        check(not bad, "second boot: no crash (%s)" % (bad or "none"))
    finally:
        r.stop()
        r.m.stop()


def ask_test(work, machine, nvdi):
    """no FOLDER= in EBACKUP.INF (a first start, or an install before it): the first opening asks where EBackup's
    folder is (guidelines 6.1); Cancel opens no window and saves nothing, Use C: saves FOLDER=C:\\EBACKUP, makes
    it and opens the window, the log going there"""
    r = speed.Rig(os.path.join(work, machine.replace(":", "-") + "-ask"), machine, nvdi=nvdi, display=":94")
    try:
        r.put(ACCFILE)
        r.write("EBACKUP.INF", "[OPTIONS]\nATARI=Rig\nNATFEATS=1\nLOG=1\n"
                               "[SET]\nNAME=Docs\nFOLDER=C:\\DOCS\nWHEN=hand\nTO=C:\\BACKUP\n")
        os.makedirs(os.path.join(r.hd, "DOCS"))
        os.makedirs(os.path.join(r.hd, "BACKUP"))
        with open(os.path.join(r.hd, "DOCS", "A.TXT"), "wb") as f:
            f.write(b"a\r\n")
        r.start(boot=180)
        end = time.time() + 150
        while time.time() < end and "EBACKACC" not in logtext(r):	# the accessory is up (slower with NVDI)
            time.sleep(3)
        time.sleep(5)
        r.menu(20, 60)
        time.sleep(5)
        r.shot("6-ask")
        x, y = button(r, 95, 41)
        r.click(x, y)				# Cancel
        time.sleep(4)
        r.shot("6b-cancelled")
        name = [n for n in os.listdir(r.hd) if n.upper() == "EBACKUP.INF"]
        inf = open(os.path.join(r.hd, name[0]), "rb").read().decode("latin-1") if name else ""
        check("FOLDER=" not in inf.split("[SET]")[0], "ask: Cancel saved no folder")
        check("EBACKUPACC opened" not in r.console(), "ask: Cancel opened no window")
        check("asked for: Cancel" in logtext(r), "ask: Cancel is in the log")
        r.menu(20, 60)
        time.sleep(5)
        x, y = button(r, 0, 41)
        r.click(x, y)				# Use C:
        time.sleep(6)
        r.shot("6c-used")
        inf = open(os.path.join(r.hd, [n for n in os.listdir(r.hd) if n.upper() == "EBACKUP.INF"][0]),
                   "rb").read().decode("latin-1")
        check("FOLDER=C:\\EBACKUP" in inf, "ask: Use C: saved FOLDER=C:\\EBACKUP")
        check(os.path.isdir(os.path.join(r.hd, "EBACKUP")), "ask: Use C: made the folder")
        check("EBACKUPACC opened" in r.console(), "ask: Use C: opened the window")
        r.key("Return")				# the window's OK
        time.sleep(3)
        # a folder that is there is never asked about again: the window opens at once (FOLDER=C:\\EBACKUP, a real folder)
        r.menu(20, 60)
        time.sleep(5)
        r.shot("6d-again")
        check(r.console().count("EBACKUPACC opened") == 2 and logtext(r).count("EBackup's folder asked for") == 1,
              "ask: a folder that exists isn't asked about again")
        r.key("Return")
        time.sleep(2)
        have = [n for n in os.listdir(os.path.join(r.hd, "EBACKUP")) if n.lower() == "ebackup.log"]
        check(bool(have), "ask: the log is in EBackup's folder (%s)" % have)
        bad = crashed(r)
        check(not bad, "ask: no crash (%s)" % (bad or "none"))
    finally:
        r.stop()
        r.m.stop()


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    work = os.path.abspath(args[0])
    machine = args[1] if len(args) > 1 else "ST:mono"
    nvdi = "--nvdi" in sys.argv
    r = speed.Rig(os.path.join(work, machine.replace(":", "-")), machine, nvdi=nvdi, display=":94")
    try:
        world(r)
        r.start(boot=180)
        what = r.describe()
        r.shot("1-desktop")
        end = time.time() + 300
        while time.time() < end and not jobs(r):
            time.sleep(3)
        got = jobs(r)
        r.shot("2-backed-up")
        check(bool(got) and " r=0 " in got[0] and " sent=12 " in got[0],
              "%s: the accessory backed the set up on its own (%s)" % (what, got[0] if got else "none"))
        latest = os.path.join(r.hd, "BACKUP", "DOCS", "LATEST", "C", "DOCS")
        have = sorted(os.listdir(latest)) if os.path.isdir(latest) else []
        check(len(have) == 12, "its 12 files in C:\\BACKUP\\DOCS\\LATEST (%d)" % len(have))
        name = [n for n in os.listdir(r.hd) if n.upper() == "EBACKUP.INF"]
        inf = open(os.path.join(r.hd, name[0]), "rb").read().decode("latin-1") if name else ""
        check(re.search(r"LAST=\d{4}-\d\d-\d\d \d\d:\d\d", inf) is not None, "EBACKUP.INF has the set's LAST=")
        # its notes whole: the accessory's stack once ran into its own words during a commit (9 Dec 2026)
        check("; Most of these are set in Options > Settings; see EBACKUP.HYP (Help).\r\n" in inf and
              "ATARI=Rig" in inf, "EBACKUP.INF written whole")
        time.sleep(120)
        check(len(jobs(r)) == 1, "not again within the hour (%d backups)" % len(jobs(r)))
        # the Desk menu: its first entry under "Desk" after the line
        r.menu(20, 60)
        time.sleep(6)
        r.shot("3-window")
        opened = "EBACKUPACC opened" in r.console()
        check(opened, "its window from the Desk menu")
        log = logtext(r)
        check("EBACKACC -- the window opened" in log and "EBACKACC -- Backed up Docs: 12 files" in log and
              "(accessory)" in log, "the log (LOG=1) has the accessory's start, its backup and the window")
        # Back up now in the window: the backup begins and the window stays (a changed file makes it send)
        with open(os.path.join(r.hd, "DOCS", "F05.TXT"), "ab") as f:
            f.write(b"changed in the window\r\n")
        x, y = button(r, -92, 49)
        r.click(x, y)
        end = time.time() + 120
        while time.time() < end and "EBACKACC -- Backed up Docs: 1 file," not in logtext(r):
            time.sleep(2)
        time.sleep(2)
        r.shot("3b-backed-up-in-the-window")
        log = logtext(r)
        check("window: Back up now: Docs" in log and "Backed up Docs: 1 file," in log,
              "Back up now in the window backed the changed file up")
        check("the window closed" not in log, "the window stayed open through the backup")
        # Open EBackup: never greyed; the program's place isn't known here: the alert says so
        x, y = button(r, 72, 49)
        r.click(x, y)
        time.sleep(4)
        r.shot("3c-open-ebackup")
        check("Open EBackup:" in logtext(r), "Open EBackup answered (its line in the log)")
        r.key("Return")			# the alert's OK
        time.sleep(3)
        bad = crashed(r)
        check(not bad, "no crash (%s)" % (bad or "none"))
    finally:
        r.stop()
        r.m.stop()
    second_boot(work, machine, nvdi, r.hd)
    ask_test(work, machine, nvdi)
    # the program running: it keeps the times, the accessory stands aside
    r = speed.Rig(os.path.join(work, machine.replace(":", "-") + "-prg"), machine, nvdi=nvdi, display=":94")
    try:
        world(r)
        r.put(os.path.join(ROOT, "binary", "ebackup.prg"), "EBACKUP")
        r.start("C:\\EBACKUP\\EBACKUP.PRG", ready="", boot=180)
        end = time.time() + 240
        while time.time() < end and "EBACKUP job backup" not in r.console():
            time.sleep(3)
        line = [l for l in r.console().splitlines() if l.startswith("EBACKUP job backup")]
        r.shot("4-program-backed-up")
        check(bool(line) and " r=0 " in line[0] and " sent=12 " in line[0],
              "the program backed the due set up while it ran (%s)" % (line[0] if line else "none"))
        check(not jobs(r) and "EBACKUPACC begins" not in r.console(), "the accessory stood aside meanwhile")
        r.key("ctrl+q")
        time.sleep(100)
        check(not jobs(r) and "EBACKUPACC begins" not in r.console(),
              "after the program quit, the accessory backed nothing up (its LAST= read again)")
        bad = crashed(r)
        check(not bad, "no crash (%s)" % (bad or "none"))
    finally:
        r.stop()
        r.m.stop()
    # a 1 MB ST: no accessory work
    r = speed.Rig(os.path.join(work, "ST-1"), "ST-1:mono", display=":94")
    try:
        world(r)
        r.start(boot=180)
        time.sleep(120)
        check(not jobs(r) and "EBACKUPACC begins" not in r.console(),
              "%s: no backup by the accessory under 2 MB" % r.describe())
    finally:
        r.stop()
        r.m.stop()
    print("all passed" if not failed else "%d failed" % failed)
    sys.exit(1 if failed else 0)


main()
