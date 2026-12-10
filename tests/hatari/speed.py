#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""EBackup's speed rig (the guidelines' Speed: the stock machines set it; decided 26 Oct 2026), on common's
(common/tests/speed/speed.py). EBACKUP.PRG built with -DAES_PROFILE=20 (make build/prof/EBACKUP.PRG) reports
every stretch of 20 ms or more between its event calls; this does what the user does, one action at a time, and
holds each action's longest stretch to the guidelines' time. A backup or a Compare is a job: the key's own
stretch is held to a key's time, its turns after it to a background slice's (100 ms on a 68000, 50 else).

A backupgate runs here, reached through FAKESTNG as in backup_test.py. The world:
  C:\\MANY      300 files in 6 folders: the set "Many", for Compare (the walk, the marks, the pane)
  C:\\LETTERS   20 small files: the set "Letters", for Back up now (each file a request over the serial line)
  C:\\BIG       one file, 60 KB on an ST (its serial line carries some 2 KB/s), 400 KB elsewhere: the set "Big",
               backed up as a job, and the transfer's rate from its job line (bytes=, ms=)
  the set "Drive": C:\\MANY backed up to a folder on the drive, C:\\BACKUP (decided 9 Dec 2026): its 300 files
               written there, then 30 of them changed and backed up again (each old copy moved into a version)
  the corpus (tests/corpus.py, docs/CORPUS.md; guidelines 1.7), to a folder on the drive: the set "Disk", its
               typical case (268 files, 3.4 MB), backed up, then a week's changes backed up; on the Falcon also
               "Heavy", the heavy case (902 files, 13.8 MB), the same two ways

    speed.py WORK [MACHINE]          (ST:mono by default; Falcon-4:16 the other stock machine)

The times are the guidelines', each action in the class EFTP's rig gives its like: a folder opened or left
(Return, Backspace) a window drawn whole, ^A a page. It prints the table and fails when an action is over its
time or the program crashed.
"""
import os
import random
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "common", "tests", "speed"))
sys.path.insert(0, os.path.join(ROOT, "common", "tools"))
import speed  # noqa: E402
sys.path.insert(0, os.path.join(ROOT, "tests"))
import corpus  # noqa: E402


def free_port():
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    p = s.getsockname()[1]
    s.close()
    return p


def jobs(r):
    return [l for l in r.console().splitlines() if l.startswith("EBACKUP job ")]


def main():
    work = os.path.abspath(sys.argv[1])
    machine = sys.argv[2] if len(sys.argv) > 2 else "ST:mono"
    subprocess.run(["make", "-s", "-C", ROOT, "build/prof/EBACKUP.PRG"], check=True)
    store = tempfile.mkdtemp(prefix="ebackup-speed-")
    port = free_port()
    gate = subprocess.Popen([sys.executable, os.path.join(ROOT, "gate", "backupgate.py"), "--store", store,
                             "--port", str(port), "--bind", "127.0.0.1", "--reserve", "0"],
                            env=dict(os.environ, PYTHONPATH=os.path.join(ROOT, "gateway")),
                            stderr=subprocess.DEVNULL)
    d = os.path.join(work, machine.replace(":", "-") + ("-nvdi" if os.environ.get("AERA_WITH_NVDI") == "1" else ""))
    shutil.rmtree(d, ignore_errors=True)
    os.makedirs(d)
    fifo = os.path.join(d, "cmd.fifo")
    r = speed.Rig(d, machine, nvdi=os.environ.get("AERA_WITH_NVDI") == "1", display=":97", extra=["--cmd-fifo", fifo])

    def undo():
        with open(fifo, "w") as f:
            f.write("hatari-event keypress 0x61\n")

    def wait_jobs(n, most=900):
        end = time.time() + most
        while time.time() < end and len(jobs(r)) < n:
            time.sleep(2)
        return jobs(r)[n - 1] if len(jobs(r)) >= n else None

    rc = 1
    try:
        r.extra += r.m.network()
        r.put(os.path.join(ROOT, "build", "prof", "EBACKUP.PRG"), "EBACKUP")
        r.write("EBACKUP.INF", "[OPTIONS]\nATARI=Speed\nGATE=127.0.0.1\nGATEPORT=%d\nNATFEATS=1\n"
                               "[SET]\nNAME=Many\nFOLDER=C:\\MANY\nWHEN=hand\n"
                               "[SET]\nNAME=Letters\nFOLDER=C:\\LETTERS\nWHEN=hand\n"
                               "[SET]\nNAME=Big\nFOLDER=C:\\BIG\nWHEN=hand\n"
                               "[SET]\nNAME=Drive\nFOLDER=C:\\MANY\nWHEN=hand\nTO=C:\\BACKUP\n"
                               "[SET]\nNAME=Disk\nFOLDER=C:\\DISK\nWHEN=hand\nTO=C:\\BACKUP2\n%s" %
                (port, "" if r.st else "[SET]\nNAME=Heavy\nFOLDER=C:\\HEAVY\nWHEN=hand\nTO=C:\\BACKUP3\n"))
        os.makedirs(os.path.join(r.hd, "BACKUP"))
        os.makedirs(os.path.join(r.hd, "BACKUP2"))
        corpus.make(os.path.join(r.hd, "DISK"), "typical")
        if not r.st:
            os.makedirs(os.path.join(r.hd, "BACKUP3"))
            corpus.make(os.path.join(r.hd, "HEAVY"), "heavy")
        rnd = random.Random(1)
        for k in range(6):
            sub = os.path.join(r.hd, "MANY", "DIR%d" % k)
            os.makedirs(sub)
            for i in range(50):
                with open(os.path.join(sub, "F%03d.%s" % (i, rnd.choice(["TXT", "DOC", "PI1"]))), "wb") as f:
                    f.write(os.urandom(rnd.randrange(1, 4000)))
        os.makedirs(os.path.join(r.hd, "LETTERS"))
        for i in range(20):
            with open(os.path.join(r.hd, "LETTERS", "L%02d.TXT" % i), "wb") as f:
                f.write(b"Dear ST,\r\n" * rnd.randrange(1, 30))
        os.makedirs(os.path.join(r.hd, "BIG"))
        with open(os.path.join(r.hd, "BIG", "BIG.BIN"), "wb") as f:
            f.write(os.urandom(60000 if r.st else 400000))
        r.start("C:\\EBACKUP\\EBACKUP.PRG", ready="AESSTART", boot=180)
        time.sleep(15)          # the first quiet turn: the Gateway asked (the info line)
        what = r.describe()

        r.act("Compare: 300 files in 6 folders", speed.KEY, lambda: r.key("ctrl+d"), job=True, moving=True)
        line = wait_jobs(1)
        if not line or " r=0 " not in line:
            print("FAIL  Compare didn't end well: %s" % line)
        r.act("Tab to the files", speed.KEY, lambda: r.key("Tab"))
        r.act("a row down", speed.KEY, lambda: r.key("Down"))
        r.act("a folder opened (Return)", speed.WINDOW, lambda: r.key("Return"))
        r.act("a row down in the folder", speed.KEY, lambda: r.key("Down"))
        r.act("^A: all selected", speed.PAGE, lambda: r.key("ctrl+a"))
        r.act("Backspace: up", speed.WINDOW, lambda: r.key("BackSpace"))
        # a dialog covering half the screen or more: 300 ms on an 8 MHz ST, 150 elsewhere (the guidelines' Speed,
        # as EFTP's rig): Settings and the Backup set dialog
        big = 300 if r.st else speed.DIALOG
        r.act("Settings opened", big, lambda: r.key("ctrl+comma"))
        r.act("Settings closed (Undo)", speed.WINDOW, undo)
        r.act("Tab to the sets", speed.KEY, lambda: r.key("Tab"))
        r.act("the next set (Letters)", speed.KEY, lambda: r.key("Down"))
        r.act("Back up now: 20 files", speed.KEY, lambda: r.key("ctrl+b"), job=True, moving=True)
        line = wait_jobs(2)
        if not line or " r=0 " not in line or " sent=20 " not in line:
            print("FAIL  the backup didn't end well: %s" % line)
        time.sleep(15)
        r.act("the next set (Big)", speed.KEY, lambda: r.key("Down"))
        r.act("Back up now: one big file", speed.KEY, lambda: r.key("ctrl+b"), job=True, moving=True)
        line = wait_jobs(3)
        f = dict(x.split("=", 1) for x in (line or "").split("|")[0].split() if "=" in x)
        if not line or " r=0 " not in line:
            print("FAIL  the big file's backup didn't end well: %s" % line)
        elif int(f.get("ms", "0")):
            print("the big file: %s bytes in %s ms, %.1f KB/s" % (f["bytes"], f["ms"],
                  int(f["bytes"]) / 1024.0 / (int(f["ms"]) / 1000.0)), flush=True)
        # to a folder on the drive: the first backup writes 300 files, the next moves 30 old copies
        # a Gateway backup's end asks the Gateway for the info line's totals at the next quiet turns (network
        # turns, a job's time): the next key waits for them, as the start does, so they aren't timed as the key's
        time.sleep(15)
        r.act("the next set (Drive)", speed.KEY, lambda: r.key("Down"))
        r.act("Back up now to the drive: 300 files", speed.KEY, lambda: r.key("ctrl+b"), job=True, moving=True)
        line = wait_jobs(4)
        if not line or " r=0 " not in line or " sent=300 " not in line:
            print("FAIL  the backup to the drive didn't end well: %s" % line)
        for k in range(6):
            sub = os.path.join(r.hd, "MANY", "DIR%d" % k)
            for n in sorted(os.listdir(sub))[:5]:
                with open(os.path.join(sub, n), "ab") as fh:
                    fh.write(b"changed")
        r.act("Back up now to the drive: 30 changed", speed.KEY, lambda: r.key("ctrl+b"), job=True, moving=True)
        line = wait_jobs(5)
        if not line or " r=0 " not in line or " sent=30 " not in line:
            print("FAIL  the second backup to the drive didn't end well: %s" % line)
        # the corpus (guidelines 1.7): its typical case, then a week's changes; on the Falcon its heavy case too
        n = 5
        for name, case in (("Disk", "typical"), ("Heavy", "heavy"))[: 1 if r.st else 2]:
            root = os.path.join(r.hd, "DISK" if case == "typical" else "HEAVY")
            time.sleep(5)       # the turns after the backup before it, as below
            r.act("the next set (%s)" % name, speed.KEY, lambda: r.key("Down"))
            r.act("Back up now to the drive: the corpus, %s (%s)" % (case, corpus.summary(root).split(",")[0]),
                  speed.KEY, lambda: r.key("ctrl+b"), job=True, moving=True)
            n += 1
            line = wait_jobs(n, 1800)
            if not line or " r=0 " not in line:
                print("FAIL  the corpus's %s backup didn't end well: %s" % (case, line))
            corpus.change(root, case)
            # the turns after a backup (the INF saved, the counts, the Gateway's line) done first: a key in a
            # long turn can lose its Control on TOS 1.04, and ^B came as a plain b (10 Dec 2026)
            time.sleep(5)
            r.act("Back up now to the drive: the corpus, %s, a week's changes" % case, speed.KEY,
                  lambda: r.key("ctrl+b"), job=True, moving=True)
            n += 1
            line = wait_jobs(n, 1800)
            if not line or " r=0 " not in line:
                print("FAIL  the corpus's %s changes didn't end well: %s" % (case, line))
        r.act("the set's dialog (^I)", big, lambda: r.key("ctrl+i"))
        r.act("the set's dialog closed (Undo)", speed.WINDOW, undo)
        r.act("About", speed.ABOUT_ST if r.st else speed.DIALOG, lambda: r.menu(40, 28))
        r.act("About closed", speed.WINDOW, lambda: r.key("Return"))
        print("on %s" % what)
        rc = r.report()
        if any(not l or " r=0 " not in l for l in [wait_jobs(k, 1) for k in range(1, n + 1)]):
            rc = 1
    finally:
        r.stop()
        gate.terminate()
        shutil.rmtree(store, ignore_errors=True)
    sys.exit(rc)


main()
