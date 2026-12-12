#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""Where EBackup's slow actions spend their time, by function (common/tests/speed/gemprof.py): the program in
Hatari's CPU profiler, from the key to its next event call, with speed.py's world (a backupgate here, C:\\MANY's
300 files in 6 folders). After a Compare of MANY: ^A, Backspace, Return, Tab, the next set, the set's dialog; then the set Drive (MANY to
C:\\BACKUP) backed up, and again after 30 of its files changed.

    gemprof.py WORK [MACHINE]          (ST:mono by default)
"""
import os
import random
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
import gemprof  # noqa: E402


def free_port():
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    p = s.getsockname()[1]
    s.close()
    return p


def main():
    work = os.path.abspath(sys.argv[1])
    machine = sys.argv[2] if len(sys.argv) > 2 else "ST:mono"
    only = sys.argv[3].split(",") if len(sys.argv) > 3 else None
    subprocess.run(["make", "-s", "-C", ROOT, "build/prof/EBACKUP.PRG"], check=True)
    elf = os.path.join(ROOT, "build", "prof", "ebackup.elf")
    store = tempfile.mkdtemp(prefix="ebackup-prof-")
    port = free_port()
    gate = subprocess.Popen([sys.executable, os.path.join(ROOT, "gate", "backupgate.py"), "--store", store,
                             "--port", str(port), "--bind", "127.0.0.1", "--reserve", "0"],
                            env=dict(os.environ, PYTHONPATH=os.path.join(ROOT, "gateway")),
                            stderr=subprocess.DEVNULL)
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    p = gemprof.Profiler(work, machine, elf, display=":98")
    r = p.rig
    try:
        r.extra += r.m.network()
        os.makedirs(os.path.join(r.hd, "EBACKUP"), exist_ok=True)
        subprocess.run([sys.executable, os.path.join(HERE, "prgsyms.py"), elf,
                        os.path.join(ROOT, "build", "prof", "EBACKUP.PRG"),
                        os.path.join(r.hd, "EBACKUP", "EBACKUP.PRG")], check=True)
        r.write("EBACKUP.INF", "[OPTIONS]\nATARI=Prof\nGATE=127.0.0.1\nGATEPORT=%d\nNATFEATS=1\n"
                               "[SET]\nNAME=Many\nFOLDER=C:\\MANY\nWHEN=hand\n"
                               "[SET]\nNAME=Letters\nFOLDER=C:\\LETTERS\nWHEN=hand\n"
                               "[SET]\nNAME=Drive\nFOLDER=C:\\MANY\nWHEN=hand\nTO=C:\\BACKUP\n" % port)
        os.makedirs(os.path.join(r.hd, "BACKUP"))
        rnd = random.Random(1)
        for k in range(6):
            sub = os.path.join(r.hd, "MANY", "DIR%d" % k)
            os.makedirs(sub)
            for i in range(50):
                with open(os.path.join(sub, "F%03d.%s" % (i, rnd.choice(["TXT", "DOC", "PI1"]))), "wb") as f:
                    f.write(os.urandom(rnd.randrange(1, 4000)))
        os.makedirs(os.path.join(r.hd, "LETTERS"))
        r.start("C:\\EBACKUP\\EBACKUP.PRG", ready="AESSTART", boot=180)
        time.sleep(15)
        p.begin()
        acts = [("compare", "^D: Compare", lambda: r.key("ctrl+d"), 30),
                ("tab", "Tab to the files", lambda: r.key("Tab"), 8),
                ("down", "a row down", lambda: r.key("Down"), 8),
                ("return", "Return: a folder opened", lambda: r.key("Return"), 8),
                ("all", "^A: all selected", lambda: r.key("ctrl+a"), 8),
                ("up", "Backspace: up", lambda: r.key("BackSpace"), 8),
                ("tabsets", "Tab to the sets", lambda: r.key("Tab"), 8),
                ("next", "the next set", lambda: r.key("Down"), 8),
                ("dialog", "^I: the set's dialog", lambda: r.key("ctrl+i"), 10),
                ("undo", "the dialog closed", lambda: r.key("Escape"), 8),
                ("tosets", "the set Drive", lambda: r.key("Down"), 8),
                ("drive", "^B: to the drive, 300 files", lambda: r.key("ctrl+b"), 90),
                ("changed", "^B: to the drive, 30 changed", lambda: (touch30(), r.key("ctrl+b")), 40)]

        def touch30():
            """30 of MANY's files a little longer, as speed.py's "30 changed" """
            for k in range(6):
                sub = os.path.join(r.hd, "MANY", "DIR%d" % k)
                for n in sorted(os.listdir(sub))[:5]:
                    with open(os.path.join(sub, n), "ab") as f:
                        f.write(b"more")

        for key, what, do, settle in acts:
            if only and key not in only and key not in ("compare", "tab", "drive"):
                do()
                time.sleep(settle)
                continue
            print(p.action(what, do, settle=settle), flush=True)
    finally:
        r.stop()
        gate.terminate()
        shutil.rmtree(store, ignore_errors=True)


main()
