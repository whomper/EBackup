#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""make itest: the backup engine (build/itest, tests/host/itest.c) against a real backupgate, started here on a
free port over a store in a temporary folder, then the store looked at from outside: every version a folder
with its MANIFEST, an unchanged file one file (one inode) in every version that has it.

    python3 tests/itest.py build/itest
"""
import os
import shutil
import socket
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..")


def free_port():
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    p = s.getsockname()[1]
    s.close()
    return p


def main():
    prog = os.path.abspath(sys.argv[1])
    store = tempfile.mkdtemp(prefix="ebackup-itest-")
    port = free_port()
    env = dict(os.environ, PYTHONPATH=os.path.join(ROOT, "gateway"))
    # ITEST_OLD_GATE: an older backupgate.py to run instead (EBackup's pieces, as before 1.3)
    gate = subprocess.Popen([sys.executable, os.environ.get("ITEST_OLD_GATE") or os.path.join(ROOT, "gate", "backupgate.py"),
                             "--store", store,
                             "--port", str(port), "--bind", "127.0.0.1", "--reserve", "0"],
                            env=env, stderr=subprocess.PIPE, text=True)
    try:
        for _ in range(50):
            try:
                socket.create_connection(("127.0.0.1", port), 0.2).close()
                break
            except OSError:
                time.sleep(0.1)
        r = subprocess.run([prog, str(port), store])
        bad = r.returncode != 0
        # the store from outside: Documents' versions share BUDGET.XLS where it didn't change
        d = os.path.join(store, "Falcon", "Documents")
        vs = sorted(v for v in os.listdir(d) if v[0] == "2")
        ok = len(vs) == 3 and all(os.path.isfile(os.path.join(d, v, "MANIFEST")) for v in vs)
        print("%s the store: 3 versions kept, each with its MANIFEST (%s)" % ("ok  " if ok else "FAIL", vs))
        bad |= not ok
        ino = {os.stat(os.path.join(d, v, "C", "DOCS", "NOTES.DOC")).st_ino for v in vs}
        ok = len(ino) == 1
        print("%s the store: NOTES.DOC, unchanged in them, one file in all three" % ("ok  " if ok else "FAIL"))
        bad |= not ok
    finally:
        gate.terminate()
        _, log = gate.communicate(timeout=10)
        shutil.rmtree(store, ignore_errors=True)
    # the log names who backed up and how much, never a file's or a set's name
    ok = "backed up" in log and "BUDGET" not in log and "Documents" not in log
    print("%s backupgate's log: who and how many, no names" % ("ok  " if ok else "FAIL"))
    bad |= not ok
    print("itest: %s" % ("failed" if bad else "all passed"))
    sys.exit(1 if bad else 0)


main()
