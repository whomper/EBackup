# EBackup

Back up the folders and files of any Atari ST, STE, TT, Falcon or FireBee to the AERA Gateway, with
versions, a compare and a restore. Written in C for GEM.

**Highlights**

- **Backup sets:** the folders to back up, what to leave out (`*.BAK *.TMP`), and when: by hand, daily at a
  time, every few hours, or when EBackup starts.
- **Only what changed:** a file is copied when its archive bit says it changed, or its date or size differs
  from the last backup; the bit is cleared only once the Gateway has the file safe.
- **Versions:** up to five versions of each set kept on the Gateway (you choose how many); files that didn't
  change are shared between versions, so a version costs only what changed.
- **Compare:** every file and folder marked New, Changed, Deleted or Same against the last backup.
- **Restore:** a file, a folder, a whole set or an older version, to its place or to another folder; it asks
  before overwriting.
- **Every Atari:** from a 1 MB ST to a Falcon, under TOS, MiNT or MagiC, and the FireBee in its own package.
- **Modern but Atari:** the family's windows, menus, keys, progress bar and help in EHypView or ST-Guide.

*EBackup is being built: its first phase is the program and the Gateway's backup service. The accessory that
backs up on a schedule comes in the second.*

## Getting started

Download the latest `ebackup-x.y.zip` from **[Releases](../../releases/latest)** (on a FireBee,
`ebackup-x.y-firebee.zip`) and unpack it. It contains:

| File | What it is |
|---|---|
| `ebackup.prg` | the program, for every ST, STE, TT and Falcon (the FireBee package: for the FireBee) |
| `ebackup.hyp`, `ebackup.ref` | the help, for EHypView or ST-Guide |
| `icons/` | the desktop icon |

1. Set up the Gateway's backup service (below).
2. Start `ebackup.prg` from anywhere, and give the Gateway's address in Options > Settings > Gateway.
3. Make a backup set, then **Back up now**. Press **Help** in EBackup for the guide.

**Needs:** TOS 1.04 or newer, MagiC, N.AES or XaAES; 640×200 or larger; 1 MB; STinG or MiNTnet; the Gateway on
your home network.

**Under TOS, put Atari's `FOLDR100.PRG` first in `AUTO`**, renamed for more room (`FOLDR400.PRG`).
TOS keeps an entry in a small internal pool for every folder a program has looked into, and halts with
"OUT OF INTERNAL MEMORY" when it runs out; a backup looks into many folders.

**With STinG, set the Delay in `STING.CPX` to suit the machine:** 10 on a Falcon or TT, 25 to 50 on an ST, as
STinG's manual says. STinG looks at the network card that often, so it sets the speed of every STinG program.

## The Gateway

EBackup keeps its backups on **[AERA-Gateway](https://github.com/whomper/AERA-Gateway)**, a small service on
a Raspberry Pi on your home network: its backup service holds each set's versions, in a folder chosen when it
is installed (the Pi's SD card, or a USB disk), and the list of files that makes Compare quick. EBackup needs it:
there is nowhere else to back up to. Its README says how to set it up.

## Building

```sh
sudo apt install gcc-m68k-linux-gnu python3   # Debian/Ubuntu; no MiNTLib needed
make            # binary/ebackup.prg, and binary/firebee/ebackup.prg
make test       # the backup engine on this computer, and the Gateway's backup service
make dist       # dist/ebackup-x.y.zip and ebackup-x.y-firebee.zip, as on the Releases page
make help HCP=/path/to/hcp   # ebackup.hyp from docs/GUIDE.md (common/tools/build-hcp.sh builds hcp)
```

`binary/` and `dist/` are what make builds; they are never committed, and a build changes no tracked
file. A release: `tools/bump.py`, commit and push, then **Actions > Release > Run workflow** on `main`
with what is new. Builds in between are never handed out: to try a change, release it.

## Source

```
src/        the backup engine: sets, scan, compare, transfer; also built for this computer in the tests
ui/         GEM: the window, dialogs, menus
gate/       backupgate, the Gateway's backup service (AERA-Gateway takes it from here)
common/     the shared AERA library (from AERA-Atari)
gateway/    the Gateway's shared code, read-only (from AERA-Gateway)
tests/      host unit tests (tests/host) and Hatari rigs (tests/hatari)
docs/       the user guide (GUIDE.md, the source of ebackup.hyp)
```

## Tests

`make test` runs the engine's and backupgate's tests on this computer; the Hatari rigs are in `tests/hatari/`.

## Licence

EBackup is free software: you can redistribute it and/or modify it under
the terms of the GNU General Public License as published by the Free
Software Foundation, either version 2 of the License, or (at your option)
any later version. It is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See [COPYING](COPYING).

Copyright (C) 2026 AERA | Erez Yaary.

---

Part of **AERA** for Atari: [ECal](https://github.com/whomper/ECal) · [EContact](https://github.com/whomper/EContact) · [EMail](https://github.com/whomper/EMail) · [EFTP](https://github.com/whomper/EFTP) · [EHypView](https://github.com/whomper/EHypView) · [ClaudeST](https://github.com/whomper/ClaudeST) · [EWeb](https://github.com/whomper/EWeb) · [EUpdate](https://github.com/whomper/EUpdate) · [EPDF](https://github.com/whomper/EPDF) · [EBackup](https://github.com/whomper/EBackup) · 8-bit: [EDOS](https://github.com/whomper/EDOS) · [EFTP_XL](https://github.com/whomper/EFTP_XL) · Gateway: [AERA-Gateway](https://github.com/whomper/AERA-Gateway)
