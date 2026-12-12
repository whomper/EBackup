#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""A big file on a real FAT disk, backed up to a folder on a drive: how long its reading takes.

GEMDOS's Fseek follows a file's clusters from its start, so a read that opens the file and seeks to where it left
off costs more the further in it is: a 13 MB file on a Falcon's hard disk went from 136 ms between pieces at its
start to 730 ms at 6 MB (10 Dec 2026). Hatari's emulated GEMDOS drive has no such cost, so this rig puts the file on
a FAT16 hard disk image on the Falcon's IDE, under EmuTOS (which reads it with its own driver):

  C:  the IDE disk: EBACKUP.INF and BIG\\BIG.TIF (BIG_MB of made-up bytes)
  D:  Hatari's GEMDOS drive: EBACKUP\\EBACKUP.PRG and BACKUP\\, the set's folder on a drive

It backs the set up and reads the engine's lines in EBACKUP.LOG: the whole time, the reading's time and its
count of reads. With the file kept open from read to read (fs_keep_open) the reading takes about as long at the
file's end as at its start, and its time grows with the file's size, not with its square.

    bigfile_test.py WORK [PRG]        PRG: binary/ebackup.prg by default; build/prof/EBACKUP.PRG or
                                      build/nokeep/EBACKUP.PRG (the accessory's way on a single-tasking TOS) for
                                      the job's turns too
"""
import os
import re
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "common", "tests", "speed"))
sys.path.insert(0, os.path.join(ROOT, "common", "tests"))
import speed  # noqa: E402

TOS = os.path.expanduser("~/.cache/aera/emutos-1.4/etos512us.img")
BIG_MB = 6
failed = 0


def check(ok, what):
    global failed
    print("%s %s" % ("ok  " if ok else "FAIL", what), flush=True)
    failed += not ok


def disk(img, work):
    """a 32 MB disk: an MBR, one FAT16 partition from 1 MB, EBACKUP.INF and BIG\\BIG.TIF on it"""
    subprocess.run(["dd", "if=/dev/zero", "of=" + img, "bs=1M", "count=32", "status=none"], check=True)
    with open(img, "r+b") as f:     # the MBR: one partition, FAT16 (type 6), from sector 2048 to the end
        f.seek(0x1BE)
        f.write(bytes([0, 0, 0, 0, 6, 0, 0, 0]) + (2048).to_bytes(4, "little") +
                (32 * 2048 - 2048).to_bytes(4, "little"))
        f.seek(0x1FE)
        f.write(b"\x55\xaa")
    subprocess.run(["mkfs.fat", "-F", "16", "--offset", "2048", img, str((32 * 1024 - 1024))], check=True,
                   capture_output=True)
    part = img + "@@1M"
    inf = os.path.join(work, "EBACKUP.INF")
    with open(inf, "w", newline="\r\n") as f:
        f.write("[OPTIONS]\nATARI=Rig\nNATFEATS=1\nLOG=1\n[SET]\nNAME=Big\nFOLDER=C:\\BIG\nWHEN=hand\n"
                "TO=D:\\BACKUP\n")
    big = os.path.join(work, "BIG.TIF")
    with open(big, "wb") as f:
        f.write(bytes((i * 7 + (i >> 9)) & 255 for i in range(BIG_MB << 20)))
    subprocess.run(["mmd", "-i", part, "::BIG"], check=True)
    subprocess.run(["mcopy", "-i", part, inf, "::EBACKUP.INF"], check=True)
    subprocess.run(["mcopy", "-i", part, big, "::BIG/BIG.TIF"], check=True)


def main():
    work = os.path.abspath(sys.argv[1])
    prg = sys.argv[2] if len(sys.argv) > 2 else os.path.join(ROOT, "binary", "ebackup.prg")
    if not os.path.isfile(TOS):
        sys.exit("bigfile_test: no EmuTOS (%s)" % TOS)
    img = os.path.join(work + "-disk", "ide.img")
    os.makedirs(os.path.dirname(img), exist_ok=True)
    disk(img, os.path.dirname(img))
    trace = os.environ.get("EB_TRACE") == "1"   # GEMDOS's calls to the console (EBACKUP.INF's rename on the IDE disk)
    r = speed.Rig(work, "Falcon-4:16", display=os.environ.get("EB_DISPLAY", ":95"),
                  extra=["--tos", TOS, "--ide-master", img, "--gemdos-drive", "skip"] +
                  (["--trace", "gemdos"] if trace else []))
    r.put(prg, "EBACKUP")
    os.makedirs(os.path.join(r.hd, "BACKUP"))
    try:
        r.start("D:\\EBACKUP\\EBACKUP.PRG", ready="", boot=120)
        time.sleep(15)
        r.key("ctrl+b")
        end = time.time() + 900
        line = None
        while time.time() < end and not line:
            time.sleep(5)
            line = next((l for l in r.console().splitlines() if l.startswith("EBACKUP job backup")), None)
        r.shot("done")
        r.key("ctrl+q")
        time.sleep(30)          # EmuTOS's buffers written to the disk before Hatari stops
    finally:
        r.stop()
        r.m.stop()
    check(line and " r=0 " in line and " sent=1 " in line, "the big file backed up (%s)" % line)
    names = subprocess.run(["mdir", "-b", "-i", img + "@@1M", "::/"], capture_output=True, text=True).stdout
    # EBACKUP.INF renamed into place on the disk: EmuTOS 1.4 keeps a rename's directory sector in its buffers until
    # a Dfree or another write, and pf_flush (common's tos_flush) does the Dfree (12 Dec 2026)
    check("EBACKUP.INF" in names.upper() and "EBACKUP.IN$" not in names.upper(),
          "C:\\EBACKUP.INF saved on the disk, no EBACKUP.IN$ left (%s)" % " ".join(names.split()))
    if trace:
        for l in r.console().splitlines():
            if re.search(r"Frename|Fdelete|EBACKUP\.IN", l):
                print("  " + l.strip())
    copy = os.path.join(r.hd, "BACKUP", "BIG", "LATEST", "C", "BIG", "BIG.TIF")
    check(os.path.isfile(copy) and os.path.getsize(copy) == BIG_MB << 20, "its copy whole on D:")
    log = next((os.path.join(r.hd, "EBACKUP", n) for n in os.listdir(os.path.join(r.hd, "EBACKUP"))
                if n.upper() == "EBACKUP.LOG"), "")
    text = open(log, errors="replace").read() if os.path.isfile(log) else ""
    m = re.search(r"reading ([\d.]+) s \((\d+) reads, the last (\d+) KB\)", text)
    ms = re.search(r" ms=(\d+)", line or "")
    if m and ms:
        print("the backup %.1f s, %d KB/s; reading %s s in %s reads, the last %s KB" %
              (int(ms.group(1)) / 1000, (BIG_MB << 10) * 1000 // max(1, int(ms.group(1))), m.group(1), m.group(2),
               m.group(3)))
    check(m is not None, "EBACKUP.LOG has the reading's line")
    # with a profiled build (build/prof, build/nokeep): the longest turn of the job, against a job's limit
    gaps = [int(g) for g in re.findall(r"AESGAP (\d+) ms job", r.console())]
    if gaps:
        print("the job's longest turn %d ms (%d of its turns %d ms or more)" %
              (max(gaps), sum(g > speed.JOB_030 for g in gaps), speed.JOB_030 + 5))
        check(max(gaps) <= speed.JOB_030, "the job's turns within %d ms" % speed.JOB_030)
    print("all passed" if not failed else "%d failed" % failed)
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
