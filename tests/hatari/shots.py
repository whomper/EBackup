#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""EBackup's showcase pictures (guidelines 1.5): the README's and docs/', taken again with one command
(make shots). The reference configuration: Falcon-4:256, TOS 4.04, NVDI, 640 x 480 in 256 colours, saved as
palette PNGs, the window filling most of the screen, the pointer off to the side.

The content is tests/corpus.py's typical case (made up: every name and byte made by the script), in C:\\HOME,
backed up to a folder on the drive, C:\\BACKUP, as the set "Home disk":
  1. screenshot.png   a backup running: the status line with the file, the per cent, the time left and the
                      speed, the family's bar under it
  2. compare.png      after a week's changes, Compare: DOCS\\NOTES opened, its files marked Changed, Same or
                      Deleted, with their sizes, dates and versions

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


def status_reach(png):
    """how far right the status line's text reaches, in pixels"""
    from PIL import Image
    im = Image.open(png).convert("L")
    w, h = im.size
    xs = [x for x in range(w - 40) for y in range(h - 32, h - 12) if im.getpixel((x, y)) < 80]
    return max(xs) if xs else 0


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
        r.write("EBACKUP.INF", "[OPTIONS]\nATARI=Falcon\nNATFEATS=1\nWINDOW=8,28,624,446\nPANES=200\n"
                               "[SET]\nNAME=Home disk\nFOLDER=C:\\HOME\nLEAVEOUT=*.BAK *.TMP\nWHEN=daily 18:00\n"
                               "TO=C:\\BACKUP\n")
        os.makedirs(os.path.join(r.hd, "BACKUP"))
        home = os.path.join(r.hd, "HOME")
        corpus.make(home, "typical")
        r.start("C:\\EBACKUP\\EBACKUP.PRG", ready="", boot=300)
        time.sleep(10)
        away()
        # the first backup: a shot while it runs (the speed comes after two seconds of sending)
        # a shot a second while it runs; the one kept is the last but one of those that show the sending (the
        # name, %, time left and speed reach past the middle of the status line; the list and the commit after
        # it show only the set's name): how long the sending lasts varies from run to run
        r.key("ctrl+b")
        t0, taken = time.time(), []
        while not jobs(r) and time.time() - t0 < 600:
            time.sleep(1)
            taken.append(r.shot("backing-up-%02d" % len(taken)))
        good = [p for p in taken if status_reach(p) > 400]
        if not good:
            raise RuntimeError("no shot of the first backup's sending")
        out.append(("screenshot.png", good[-2] if len(good) > 1 else good[-1]))
        wait_jobs(r, 1)
        time.sleep(4)
        # a week's changes, then Compare: the pane's marks, its first folder opened
        corpus.change(home, "typical")
        r.key("ctrl+d")
        wait_jobs(r, 2)
        time.sleep(8)
        # the files pane: DOCS, then its NOTES opened (.., LETTERS, NEW, NOTES), the files' rows marked
        for k in ("Tab", "Down", "Return", "Down", "Down", "Down", "Return"):
            r.key(k)
            time.sleep(2)
        time.sleep(3)
        away()
        out.append(("compare.png", r.shot("compare-raw")))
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
