#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""EBACKUP.PRG backs up, compares and backs up again, through a real backupgate on this computer.

backupgate (gate/backupgate.py) runs here on a free port over a store of its own; the Atari reaches it through
FAKESTNG and its serial bridge (common/tools/fakesting: machines.py's network()), at 127.0.0.1. C:\\DOCS holds a
few files, a folder and one left out (*.BAK); EBACKUP.INF names the set and the Gateway, with NATFEATS=2 so the
program says each job's end on the console ("EBACKUP job ...").

  1. ^B: the first backup, every file New and sent; on the Gateway its version with each file, byte for byte.
  2. ^D: Compare, every file Same.
  3. a file changed (its size) and one added on the host's side of C:, then ^D: 1 changed, 1 new.
  4. ^B: the two sent; the Gateway's second version.
  5. NOTES.DOC deleted and BUDGET.XLS spoilt on the host's side, ^D, Tab to the files, the deleted NOTES.DOC
     selected, ^R and Return: the newest version, to its place, asks nothing; NOTES.DOC is back as backed up.
  6. Tab to the sets, ^R and Return: the whole set; BUDGET.XLS is there, so it asks; Esc cancels: stopped,
     BUDGET.XLS left as it is.
A screenshot after each step in WORK/shots. Hatari's emulated C: keeps no archive bit (tests/hatari/archbit.py):
the date and size find the changes here.

With EB_LOG=1 Write a log is on: EBACKUP.LOG in C:\\EBACKUP has each exchange's times and the totals.

With EB_LOCAL=1 the set backs up to a folder on the Atari's own drive instead, C:\\BACKUP (TO= in the INF,
decided 9 Dec 2026), with no network at all: the same steps, the store looked at in the folder (LATEST, VERSIONS).

    backup_test.py WORK [MACHINE]          (ST by default: TOS 1.04, 8 MHz)
"""
import os
import shutil
import socket
import subprocess
import re
import sys
import tempfile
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


def free_port():
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    p = s.getsockname()[1]
    s.close()
    return p


def wait_job(r, n, timeout=300):
    """the n-th "EBACKUP job" line on the console (1-based), or None"""
    t_end = time.time() + timeout
    while time.time() < t_end:
        lines = [l for l in r.console().splitlines() if l.startswith("EBACKUP job ")]
        if len(lines) >= n:
            return lines[n - 1]
        time.sleep(2)
    return None


def fields(line):
    head = line.split("|", 1)[0].split()
    return {k: v for k, v in (x.split("=", 1) for x in head if "=" in x)}


def versions(r, store, local):
    """the set's versions, oldest first: the Gateway's folders, or the drive's VERSIONS lines"""
    if local:
        p = os.path.join(r.hd, "BACKUP", "DOCUMENT", "VERSIONS")
        return [l.split("\t")[1] for l in open(p).read().splitlines() if l.count("\t") >= 3] \
            if os.path.isfile(p) else []
    d = os.path.join(store, "Rig", "Documents")
    return sorted(v for v in os.listdir(d) if v[0] == "2") if os.path.isdir(d) else []


def main():
    work = os.path.abspath(sys.argv[1])
    machine = sys.argv[2] if len(sys.argv) > 2 else "ST"
    store = tempfile.mkdtemp(prefix="ebackup-rig-")
    port = free_port()
    gate = subprocess.Popen([sys.executable, os.path.join(ROOT, "gate", "backupgate.py"), "--store", store,
                             "--port", str(port), "--bind", "127.0.0.1", "--reserve", "0"],
                            env=dict(os.environ, PYTHONPATH=os.path.join(ROOT, "gateway")),
                            stderr=open(os.path.join(tempfile.gettempdir(), "ebackup-rig-gate.log"), "w"))
    nvdi = os.environ.get("AERA_WITH_NVDI") == "1"	# the reference Falcon runs NVDI
    local = os.environ.get("EB_LOCAL") == "1"
    r = speed.Rig(os.path.join(work, machine.replace(":", "-") + ("-nvdi" if nvdi else "") + ("-local" if local else "")),
                  machine, nvdi=nvdi, display=":95")
    try:
        if not local:
            r.extra += r.m.network()
        r.put(os.path.join(ROOT, "binary", "ebackup.prg"), "EBACKUP")
        r.write("EBACKUP.INF", "[OPTIONS]\nATARI=Rig\nGATE=127.0.0.1\nGATEPORT=%d\nNATFEATS=2\n%s"
                               "[SET]\nNAME=Documents\nFOLDER=C:\\DOCS\nLEAVEOUT=*.BAK\nWHEN=hand\n%s" %
                (port, "LOG=1\n" if os.environ.get("EB_LOG") == "1" else "", "TO=C:\\BACKUP\n" if local else ""))
        if local:
            os.makedirs(os.path.join(r.hd, "BACKUP"))
        docs = os.path.join(r.hd, "DOCS")
        os.makedirs(os.path.join(docs, "SUB"))
        data = {"BUDGET.XLS": os.urandom(40000), "NOTES.DOC": b"notes " * 168 + b"note", "EMPTY.TXT": b"",
                os.path.join("SUB", "LETTER.TXT"): b"Dear ST,\r\n" * 50, "OLD.BAK": b"left out"}
        for n, d in data.items():
            with open(os.path.join(docs, n), "wb") as f:
                f.write(d)
        r.start("C:\\EBACKUP\\EBACKUP.PRG", ready="", boot=120)
        time.sleep(20)          # the start and the first quiet turn's question to the Gateway
        what = r.describe()
        r.shot("1-started")

        r.key("ctrl+b")
        line = wait_job(r, 1)
        r.shot("2-backed-up")
        f = fields(line or "")
        check(line and f.get("r") == "0" and f.get("sent") == "4" and f.get("new") == "4",
              "%s: ^B, the first backup: 4 files sent (%s)" % (what, line))
        vs = versions(r, store, local)
        here = os.path.join(r.hd, "BACKUP", "DOCUMENT", "LATEST") if local else \
            os.path.join(store, "Rig", "Documents", vs[0]) if vs else ""
        same = vs and all(os.path.isfile(os.path.join(here, "C", "DOCS", n)) and
                          open(os.path.join(here, "C", "DOCS", n), "rb").read() == d
                          for n, d in data.items() if not n.endswith(".BAK"))
        check(len(vs) == 1 and same, "the %s's version holds each file byte for byte, not OLD.BAK (%s)" %
              ("folder" if local else "Gateway", vs))

        r.key("ctrl+d")
        line = wait_job(r, 2)
        r.shot("3-compared")
        f = fields(line or "")
        check(line and f.get("r") == "0" and f.get("same") == "4" and f.get("new") == "0" and f.get("changed") == "0",
              "^D, Compare: every file Same (%s)" % line)
        # NOTES.DOC is 1012 bytes: "1012 bytes" fills the Size column, and the date must stay apart from it (it
        # ran into the date at 10 wide, 10 Dec 2026)
        time.sleep(6)
        rows = [l for l in r.console().splitlines() if l.startswith("EBACKUP row NOTES.DOC|")]
        check(rows and re.search(r"1012 bytes +\d\d\.\d\d\.\d\d", rows[-1]) is not None,
              "the Compare pane's NOTES.DOC: its size and date apart (%s)" % (rows[-1] if rows else "no row"))

        with open(os.path.join(docs, "NOTES.DOC"), "ab") as fh:
            fh.write(b"more")
        with open(os.path.join(docs, "INVOICE.TXT"), "wb") as fh:
            fh.write(b"invoice")
        r.key("ctrl+d")
        line = wait_job(r, 3)
        r.shot("4-compared-again")
        f = fields(line or "")
        check(line and f.get("changed") == "1" and f.get("new") == "1",
              "a change and a new file: Compare says 1 changed, 1 new (%s)" % line)

        r.key("ctrl+b")
        line = wait_job(r, 4)
        r.shot("5-backed-up-again")
        f = fields(line or "")
        check(line and f.get("r") == "0" and f.get("sent") == "2", "^B again: the 2 sent (%s)" % line)
        vs = versions(r, store, local)
        check(len(vs) == 2, "the %s keeps 2 versions (%s)" % ("folder" if local else "Gateway", vs))
        if local:
            old = os.path.join(r.hd, "BACKUP", "DOCUMENT", "V", "00000001", "C", "DOCS", "NOTES.DOC")
            check(os.path.isfile(old) and open(old, "rb").read() == b"notes " * 168 + b"note",
                  "the folder: NOTES.DOC's first copy moved into V\\00000001")
        os.remove(os.path.join(docs, "NOTES.DOC"))
        with open(os.path.join(docs, "BUDGET.XLS"), "wb") as fh:
            fh.write(b"spoilt")
        r.key("ctrl+d")
        line = wait_job(r, 5)
        f = fields(line or "")
        check(line and f.get("deleted") == "1" and f.get("changed") == "1", "^D: 1 deleted, 1 changed (%s)" % line)
        # the rows: SUB\, BUDGET.XLS, EMPTY.TXT, INVOICE.TXT, NOTES.DOC
        r.key("Tab")
        for _ in range(5):
            r.key("Down")
            time.sleep(1)
        r.shot("6-notes-selected")
        r.key("ctrl+r")
        time.sleep(15)
        r.shot("7-versions")
        r.key("Return")
        line = wait_job(r, 6)
        r.shot("8-restored")
        f = fields(line or "")
        back = os.path.exists(os.path.join(docs, "NOTES.DOC")) and \
            open(os.path.join(docs, "NOTES.DOC"), "rb").read() == b"notes " * 168 + b"note" + b"more"
        check(line and line.startswith("EBACKUP job restore") and f.get("r") == "0" and f.get("done") == "1" and back,
              "^R on the deleted NOTES.DOC, Return: back as backed up (%s)" % line)
        # its versions again, now it is back: the newest is the file on the Atari ("on the Atari now", which a
        # line's fields read wrongly never showed, 10 Dec 2026); Esc leaves the dialog
        start = len(r.console())
        r.key("ctrl+r")
        time.sleep(15)
        r.shot("8b-versions-again")
        vrows = [l for l in r.console()[start:].splitlines() if l.startswith("EBACKUP vrow ")]
        check(len(vrows) == 2 and vrows[0].endswith("on the Atari now") and "1016 bytes" in vrows[0] and
              not vrows[1].endswith("on the Atari now"),
              "^R on NOTES.DOC once more: 2 versions, the newest on the Atari now (%s)" % vrows)
        r.key("Escape")
        time.sleep(3)

        r.key("Tab")
        time.sleep(1)
        r.key("ctrl+r")
        time.sleep(15)
        r.shot("9-set-versions")
        # the set's versions: each with its bytes (5 files of some 1 KB), not its count of files
        vrows = [l for l in r.console().splitlines() if l.startswith("EBACKUP vrow ")][-2:]
        check(len(vrows) == 2 and all(re.search(r"\d+ (KB|bytes)$", v) for v in vrows) and
              not any(re.search(r" [45] bytes$", v) for v in vrows),
              "^R on the set: 2 versions, each with its bytes (%s)" % vrows)
        r.key("Return")
        time.sleep(15)
        r.shot("10-asked")
        r.key("Escape")
        line = wait_job(r, 7)
        r.shot("11-cancelled")
        f = fields(line or "")
        check(line and f.get("r") == "-1" and f.get("error") == "6" and
              open(os.path.join(docs, "BUDGET.XLS"), "rb").read() == b"spoilt",
              "^R on the set asks before BUDGET.XLS; Esc: stopped, it left as it is (%s)" % line)

        r.key("ctrl+q")
        time.sleep(5)
        bad = crashed(r)
        check(not bad, "quit with ^Q, no crash (%s)" % (bad or "none"))
    finally:
        r.stop()
        r.m.stop()
        gate.terminate()
        shutil.rmtree(store, ignore_errors=True)
    print("all passed" if not failed else "%d failed" % failed)
    sys.exit(1 if failed else 0)


main()
