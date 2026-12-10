#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""EBackup's corpus (guidelines 1.7): a real disk's folders, made to match real ones, for the rigs and the speed
rows. Made here, never fetched and never committed: every name is made up, every byte made by this script from a
fixed seed, so a case is the same on every run. docs/CORPUS.md lists the cases.

  corpus.py DIR typical|heavy        make the case in DIR (DIR\\DOCS, DIR\\PICTURES ...)
  corpus.py DIR typical|heavy change the changes between two backups: some files written again, some new,
                                     some deleted, as a week's use

The cases:
  typical   a Falcon's or an ST's hard disk partition as used day to day: letters and notes (many small
            texts), pictures in the Atari's formats (32 KB screens), a few songs, programs with their
            resources and settings, games in folders six deep: 268 files, 3.4 MB, the largest 266 KB
  heavy     a well-filled partition: three times the letters, notes, pictures and programs, folders eight
            deep, two big files of 1 MB (an archive and a sample), many files of a few hundred bytes: 902 files,
            13.8 MB. The speed rows time it on the stock Falcon (an ST's drive at 17 KB/s would take 13 minutes)
  change    a week's use, between two backups: one file in ten written again, one in twenty new, one in forty
            deleted (typical: 274 files after it; heavy: 927)
"""
import os
import random
import sys

WORDS = ("the of and to in is was that for it with as on be at by this had not are but from or have an they which "
         "one you were all her she there would their we him been has when who will more no if out so said what up "
         "its about into than them can only other new some could time these two may then do first any my now such "
         "like our over man me even most made after also did many before must through back years where much your "
         "way well down should because each just those people how too little state good very make world still own "
         "see men work long get here between both life being under never day same another know while last might "
         "us great old year off come since against go came right used take three Atari Falcon disk letter music "
         "concert rehearsal invoice meeting garden recipe holiday weather budget printer modem floppy").split()


def name(rnd, ext):
    """an 8.3 name, made up"""
    stem = "".join(rnd.choice("ABCDEFGHIJKLMNOPQRSTUVWXYZ") for _ in range(rnd.randint(3, 6)))
    return stem + rnd.choice("0123456789") * rnd.randint(0, 2) + "." + ext


def text(rnd, size):
    out, n = [], 0
    while n < size:
        line = " ".join(rnd.choice(WORDS) for _ in range(rnd.randint(6, 14))).capitalize() + ".\r\n"
        out.append(line)
        n += len(line)
    return "".join(out)[:size].encode("latin-1")


def binary(rnd, size):
    # a picture's or a program's bytes: runs and noise, not all random (as real files compress)
    b = bytearray()
    while len(b) < size:
        if rnd.random() < 0.4:
            b += bytes([rnd.randrange(256)]) * rnd.randint(4, 64)
        else:
            b += bytes(rnd.randrange(256) for _ in range(rnd.randint(16, 128)))
    return bytes(b[:size])


def put(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(data)


def make(root, case):
    rnd = random.Random("ebackup-corpus-" + case)
    k = 3 if case == "heavy" else 1
    # letters and notes: many small texts
    for y in range(2020, 2020 + 2 * k):
        for _ in range(45):
            put(os.path.join(root, "DOCS", "LETTERS", str(y), name(rnd, "TXT")), text(rnd, rnd.randint(600, 6000)))
    for _ in range(40 * k):
        put(os.path.join(root, "DOCS", "NOTES", name(rnd, "DOC")), text(rnd, rnd.randint(300, 20000)))
    # pictures: 32 KB screens (Degas, NEO) and a few bigger images
    for d in ("TRIPS", "FAMILY", "ART")[: 2 + (k > 1)]:
        for _ in range(12 * k):
            put(os.path.join(root, "PICTURES", d, name(rnd, rnd.choice(("PI1", "PI3", "NEO")))), binary(rnd, 32034))
        for _ in range(2 * k):
            put(os.path.join(root, "PICTURES", d, name(rnd, "IMG")), binary(rnd, rnd.randint(40000, 150000)))
    # music: a few modules and samples
    for _ in range(6 * (1 + (k > 1))):
        put(os.path.join(root, "MUSIC", name(rnd, rnd.choice(("MOD", "SND")))), binary(rnd, rnd.randint(60000, 300000)))
    # programs: their PRG, RSC, INF and help
    for _ in range(8 * k):
        p = name(rnd, "PRG")[:-4]
        put(os.path.join(root, "PROGRAMS", p, p + ".PRG"), binary(rnd, rnd.randint(20000, 120000)))
        put(os.path.join(root, "PROGRAMS", p, p + ".RSC"), binary(rnd, rnd.randint(2000, 12000)))
        put(os.path.join(root, "PROGRAMS", p, p + ".INF"), text(rnd, rnd.randint(200, 900)))
    # a game, folders deep (k=3: six deep)
    depth = 4 if k == 1 else 6
    for g in range(2 * k):
        d = [os.path.join(root, "GAMES", "GAME%d" % g)]
        for lv in range(depth):
            d.append("LEVEL%d" % lv)
            for _ in range(5):
                put(os.path.join(*d, name(rnd, "DAT")), binary(rnd, rnd.randint(500, 9000)))
    # many files of a few hundred bytes (settings, high scores, desktop notes)
    for _ in range(40 * k):
        put(os.path.join(root, "MISC", name(rnd, rnd.choice(("INF", "CFG", "HI", "TXT")))), text(rnd, rnd.randint(40, 700)))
    if case == "heavy":
        put(os.path.join(root, "ARCHIVE", "OLDDISK.ZIP"), binary(rnd, 1 << 20))
        put(os.path.join(root, "MUSIC", "CONCERT.AVR"), binary(rnd, 1 << 20))


def change(root, case):
    """a week's use: one file in ten written again (a little longer), one in twenty new, one in forty deleted"""
    rnd = random.Random("ebackup-corpus-change-" + case)
    files = sorted(os.path.join(d, f) for d, _, fs in os.walk(root) for f in fs)
    for p in files:
        x = rnd.random()
        if x < 0.025:
            os.remove(p)
        elif x < 0.125:
            with open(p, "ab") as f:
                f.write(text(rnd, rnd.randint(20, 400)))
    for _ in range(len(files) // 20):
        put(os.path.join(root, "DOCS", "NEW", name(rnd, "TXT")), text(rnd, rnd.randint(500, 4000)))


def summary(root):
    n = size = deepest = 0
    big = 0
    for d, _, fs in os.walk(root):
        deepest = max(deepest, os.path.relpath(d, root).count(os.sep) + 1)
        for f in fs:
            s = os.path.getsize(os.path.join(d, f))
            n += 1
            size += s
            big = max(big, s)
    return "%d files, %.1f MB, folders %d deep, the largest %d KB" % (n, size / 1048576, deepest, big >> 10)


if __name__ == "__main__":
    root, case = sys.argv[1], sys.argv[2]
    if case not in ("typical", "heavy"):
        sys.exit("corpus.py DIR typical|heavy [change]")
    if len(sys.argv) > 3 and sys.argv[3] == "change":
        change(root, case)
    else:
        make(root, case)
    print(summary(root))
