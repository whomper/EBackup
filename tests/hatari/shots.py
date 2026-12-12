#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""EBackup's showcase pictures (guidelines 1.5): the README's and docs/', taken again with one command
(make shots). The reference configuration: Falcon-4:256, TOS 4.04, NVDI, 640 x 480 in 256 colours, saved as
palette PNGs, the window filling most of the screen, the pointer off to the side.

The content is tests/corpus.py's typical case (made up: every name and byte made by the script), in C:\\HOME,
backed up to a folder on the drive, C:\\BACKUP, as the set "Home disk":
  1. compare.png      after three weeks backed up and a fourth's changes, Compare: DOCS\\NOTES opened, its
                      files marked Changed, Same or Deleted, with their sizes, dates and versions
  2. restore.png      Restore... on MISC\\OVIM9.CFG: its three versions on the drive, a minute apart, the newest
                      on the Atari now, To its place or To a folder (a running backup leaves the files pane
                      empty, so it isn't one of them)

    shots.py WORK [--keep]        the pictures in WORK/shots, and copied to docs/ with --keep (make shots)
"""
import os
import shutil
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "common", "tests", "speed"))
sys.path.insert(0, os.path.join(ROOT, "tests"))
import speed  # noqa: E402
import corpus  # noqa: E402


def palette(src, dst):
    """the screen's 256 colours as a palette PNG"""
    from PIL import Image
    im = Image.open(src).convert("RGB")
    im.quantize(colors=256, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE).save(dst, optimize=True)


RESTORE_FILE = "OVIM9.CFG"     # in MISC: three versions of three sizes, the newest the file on the Atari now


def jobs(r):
    return [l for l in r.console().splitlines() if l.startswith("EBACKUP job ")]


def wait_jobs(r, n, most=600):
    end = time.time() + most
    while time.time() < end and len(jobs(r)) < n:
        time.sleep(2)
    return len(jobs(r)) >= n


def main():
    work = os.path.abspath(sys.argv[1])
    keep = "--keep" in sys.argv
    r = speed.Rig(os.path.join(work, "Falcon-4-256"), "Falcon-4:256", nvdi=True, display=":93")
    out = []

    def away():
        """the pointer to the screen's bottom right corner, off the window: TOS's own Alternate and the cursor
        keys (8 pixels a press), as Hatari's Falcon takes no move of the host's mouse"""
        for _ in range(45):
            r.key("alt+Right")
        for _ in range(35):
            r.key("alt+Down")
        time.sleep(1)

    try:
        r.put(os.path.join(ROOT, "binary", "ebackup.prg"), "EBACKUP")
        r.write("EBACKUP.INF", "[OPTIONS]\nATARI=Falcon\nNATFEATS=2\nWINDOW=8,28,624,446\nPANES=200\n"
                               "[SET]\nNAME=Home disk\nFOLDER=C:\\HOME\nLEAVEOUT=*.BAK *.TMP\nWHEN=daily 18:00\n"
                               "TO=C:\\BACKUP\n")
        os.makedirs(os.path.join(r.hd, "BACKUP"))
        home = os.path.join(r.hd, "HOME")
        corpus.make(home, "typical")
        r.start("C:\\EBACKUP\\EBACKUP.PRG", ready="", boot=300)
        time.sleep(10)
        away()
        # three weeks backed up: the first backup, then two weeks' changes, each backed up (versions to choose from)
        r.key("ctrl+b")
        wait_jobs(r, 1)
        for k in (2, 3):
            time.sleep(61)      # a minute apart: the versions' times differ
            corpus.change(home, "typical")
            r.key("ctrl+b")
            wait_jobs(r, k)
        time.sleep(4)
        # a fourth week's changes, then Compare: the pane's marks, DOCS\NOTES opened
        corpus.change(home, "typical")
        r.key("ctrl+d")
        wait_jobs(r, 4)
        time.sleep(8)
        # the files pane: DOCS, then its NOTES opened (.., LETTERS, NEW, NOTES), the files' rows marked
        for k in ("Tab", "Down", "Return", "Down", "Down", "Down", "Return"):
            r.key(k)
            time.sleep(2)
        time.sleep(3)
        away()
        out.append(("compare.png", r.shot("compare-raw")))
        # Restore... on MISC\\OVIM9.CFG, changed in each of the first weeks: 99, 334 and 637 bytes, the newest
        # the file on the Atari now. Up twice (Backspace) to the set's top, MISC its third folder (DOCS, GAMES,
        # MISC); its row found in the rows the pane drew (NATFEATS=2), the first Down choosing the first
        for k in ("BackSpace", "BackSpace", "Home", "Down", "Down"):
            r.key(k)
            time.sleep(2)
        start = len(r.console())
        r.key("Return")
        time.sleep(5)
        drawn = []
        for l in r.console()[start:].splitlines():
            if l.startswith("EBACKUP row "):
                name = l[len("EBACKUP row "):].split("|")[0]
                if name in drawn:
                    break
                drawn.append(name)
        if RESTORE_FILE not in drawn:
            raise RuntimeError("%s isn't among the rows drawn: %s" % (RESTORE_FILE, drawn))
        for _ in range(drawn.index(RESTORE_FILE) + 1):
            r.key("Down")
            time.sleep(1)
        r.key("ctrl+r")
        time.sleep(6)
        away()
        out.append(("restore.png", r.shot("restore-raw")))
    finally:
        r.stop()
        r.m.stop()
    for name, raw in out:
        dst = os.path.join(r.shots, name)
        palette(raw, dst)
        print(dst)
        if keep:
            shutil.copy(dst, os.path.join(ROOT, "docs", name))


if __name__ == "__main__":
    main()
