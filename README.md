# EBackup

<img src="docs/icon16.png" width="96" align="right" alt="EBackup icon: a clock in a dark bezel, ringed by a blue arrow turning back">

*Time travel for your files, on any Atari.* EBackup keeps your Atari's folders safe on the AERA Gateway at
home, with no floppies and no second hard disk, and any day's copy of a file comes back in a few clicks.

**Highlights**

- **Any day's file, back in a few clicks:** the letter you wrote over last Tuesday, the folder you deleted, a
  whole drive. Pick the version, Restore, and it is back with its own date.
- **Only what changed is copied:** the first backup takes all; after that a few changed letters go in seconds,
  even on a 1 MB ST.
- **See before you back up:** Compare marks every file and folder New, Changed, Deleted or Same against the last
  backup, and shows how many versions the Gateway keeps of each.
- **Ten versions for little more than one:** files that didn't change are shared between versions, so a week of
  backups of a 40 MB hard disk costs only what changed.
- **Safe all the way:** a file counts as backed up only once the Gateway has it; every restored file is checked;
  it asks before writing over anything; a backup stopped halfway goes on from there next time.
- **Every Atari, one Gateway:** from a 1 MB ST to the STE, TT and Falcon, and the FireBee in a package of its
  own, built for its ColdFire; under TOS, EmuTOS, MiNT or MagiC. Several Ataris back up to the same AERA
  Gateway, each under its own name.
- **Looks and works like the rest of AERA:** the family's window, keys and menus, a progress bar with the time
  left, and the guide on the Help key.

![EBackup on a Falcon in 640x480 with 256 colours: the backup sets on the left, a set compared with its last backup on the right, its files marked Same, Changed or Deleted with their sizes, dates and versions](docs/compare.png)

![Restore on one file: its three versions, a minute apart and each of its own size, the newest the file on the Atari now, to its place or to a folder](docs/restore.png)

## Getting started

Download the latest `ebackup-x.y.zip` from **[Releases](../../releases/latest)** (on a FireBee,
`ebackup-x.y-firebee.zip`) and unpack it:

| File | What it is |
|---|---|
| `ebackup.prg` | the program (in the FireBee package, built for the FireBee) |
| `ebackup.acc` | E-Backup, the desk accessory that backs up at the sets' times (not on a 1 MB ST) |
| `ebackup.hyp`, `ebackup.ref` | the guide, for EHypView or ST-Guide (the Help key) |
| `icons/` | the desktop icon |

1. Install the Gateway's backup service (below).
2. Start `ebackup.prg`, and give the Gateway's address in **Options > Settings > Gateway**.
3. **Backup > New set...**, then **Back up now**.

A set backs up when you say so, when the Atari or EBackup starts, daily at a time or every few hours. The times
are kept by `ebackup.acc` in the boot drive's root (or the accessories' folder) in the background, or by EBackup
while it is open. Under MagiC or MiNT the accessory runs side by side with everything, and EBackup hands it its
backups.

**Needs:** TOS 1.04 or newer, EmuTOS, MagiC or MiNT; 640×200 or larger; 1 MB; STinG or MiNTnet; the AERA
Gateway 1.93 or newer on your home network (1.88 works, more slowly). Under TOS, put Atari's `FOLDR100.PRG` first in `AUTO`, renamed for
more room (`FOLDR400.PRG`): a backup looks into many folders.

## How it reaches the Gateway

EBackup keeps its backups on the **[AERA Gateway](https://github.com/whomper/AERA-Gateway)** on your home
network; the Gateway's page says what it runs on and how to set it up. Its backup service holds each set's
versions and the list of files that makes Compare quick. On the Gateway, with 1.93 or newer (1.88 works,
more slowly: each file goes in pieces there, not as one stream):

```sh
sudo aera-gateway install backup                 # the backups in the Gateway's own storage
sudo aera-gateway install backup --store DIR     # or in DIR, on a disk of your choice
```

The store needs a disk that keeps hard links (not FAT or exFAT). The service listens on port 8980, on the home
network only, and its log names which Atari backed up, never what.

## Building

```sh
sudo apt install gcc-m68k-linux-gnu python3   # Debian/Ubuntu
make            # binary/ebackup.prg and .acc, and the FireBee's in binary/firebee/
make test       # the backup engine and the Gateway's backup service, on this computer
make dist       # the two zips of a release (needs hcp: common/tools/build-hcp.sh)
```

`binary/` and `dist/` are never committed. Releases come from the Release workflow on `main`.

## Source

```
src/        the backup engine: sets, scan, backup, restore (also built for this computer)
ui/         GEM: the window, dialogs, menus; ebackacc.c, the accessory
gate/       backupgate, the Gateway's backup service (AERA-Gateway takes it from here)
common/     the shared AERA library (from AERA-Atari)
gateway/    the Gateway's shared code, read-only (from AERA-Gateway)
tests/      host tests, and the rigs for the emulated machines (Hatari, ARAnyM)
docs/       the guide (GUIDE.md, the source of ebackup.hyp)
```

## Tests

EBackup is tested on a real Falcon and in daily use there, and on the family's emulated machines: the ST (1 MB
too), STE, TT and FireBee, under TOS, EmuTOS and MiNT.

- `make test`, `make itest`: the engine and backupgate on this computer, and the engine against a real
  backupgate (backups, versions, restore byte for byte).
- `tests/hatari/`: the emulated machines with real TOS (back up, compare, restore, the dialogs, speed); the
  accessory, first and second boot (`acc_test.py`); the two side by side under XaAES (`par_test.py`).
- `make aranym`: MiNT and XaAES on a 32-bit screen.

## Licence

EBackup is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
License as published by the Free Software Foundation, either version 2 of the License, or (at your option) any
later version. See [COPYING](COPYING).

Copyright (C) 2026 AERA | Erez Yaary.

---

Part of **AERA** for Atari: [ECal](https://github.com/whomper/ECal) · [EContact](https://github.com/whomper/EContact) · [EMail](https://github.com/whomper/EMail) · [EFTP](https://github.com/whomper/EFTP) · [EHypView](https://github.com/whomper/EHypView) · [ClaudeST](https://github.com/whomper/ClaudeST) · [EWeb](https://github.com/whomper/EWeb) · [EUpdate](https://github.com/whomper/EUpdate) · [EPDF](https://github.com/whomper/EPDF) · [EBackup](https://github.com/whomper/EBackup) · [EPlay](https://github.com/whomper/EPlay) · [EVideo](https://github.com/whomper/EVideo) · 8-bit: [EDOS](https://github.com/whomper/EDOS) · [EFTP_XL](https://github.com/whomper/EFTP_XL) · Gateway: [AERA-Gateway](https://github.com/whomper/AERA-Gateway)
