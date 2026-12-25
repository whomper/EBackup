# Notes for working on EBackup

EBackup is one of the AERA Atari apps (ECal, EContact, EMail, EFTP, EHypView, ClaudeST, EWeb, EPDF, EPlay,
EUpdate, EVideo and the rest). They are meant to look and behave as one family.

## For every AERA app

These come from AERA-Atari's repo template and are the same in every app's CLAUDE.md.

- **Follow the AERA Atari app guidelines** ([ATARI-APP-GUIDELINES.md](https://github.com/whomper/AERA-Atari/blob/main/standards/ATARI-APP-GUIDELINES.md)). Pay most
  attention to:
  - About box
  - family shortcuts
  - PRG/ACC rules
  - context menus
  - VA_START, help, alerts
  - INF location

  When a change touches one of these, do it the guideline's way, even if the old code here did it
  differently.
- **Never build a window, dialog or menu from the guidelines' words alone** (decided 9 Nov 2026): open the
  family's real one in Hatari and copy its code (guidelines 5.6). A mock-up for the owner is a Hatari shot of the
  real thing changed, never a drawing.
- **Speed is set by the stock machines** (decided 26 Oct 2026; the guidelines' "Speed"): an 8 MHz ST
  and a stock Falcon (`ST`, `ST-1`, `Falcon-4`), not an accelerated one. Design and code for them: draw only
  what changed, keep the 68000's slow operations out of inner loops, do work once. A change to
  drawing, a loop over the data or the start gives its `AESGAP` stretches on `ST` and `Falcon-4`,
  before and after, in its commit message. A GEM release passes the speed rig within the
  guidelines' times.
- **A new capability goes to the hub first** (decided 5 Nov 2026; guidelines 1.2): before building anything the family might share (a keyboard, a dialog, a format, a protocol, a helper, a setting), ask the hub whether `common/` has it or should get it. Never write your own copy.
- **Shared code lives in [AERA-Atari](https://github.com/whomper/AERA-Atari).** Files under `common/` come from it. Change them
  there, not here, and pull them in with `tools/sync-common.sh`. A fix made only in this repo will drift
  again.
- **Build and test before every push:** `make` with no warnings and `make test`, plus this repo's
  own checks (below): `make itest` when network code changed, the Hatari rigs in `tests/hatari/` when
  the GEM side changed.
- **Versions and releases:** `VERSION` changes only in a release commit. A release: `tools/bump.py`,
  commit, push, then run the Release workflow on `main` with the notes (or push a tag `vX.Y` made with
  `git tag -a`); it tests, builds, tags vX.Y and publishes each file and the zip as a GitHub Release.
  A build must leave every tracked file unchanged and shows the version in `VERSION` as it is (there is
  no `-dev` label). Don't
  commit built programs, help files or certificates (`binary/`, `dist/`). Never reuse a number.
- **Only formal releases leave the build machine.** The owner gets vX.Y releases made by the Release workflow from
  `main`, nothing else: no test builds, no CI artifacts, no builds from a branch.
  Work lands on `main`; to try a fix on real hardware, release it. If a release doesn't work, fix
  forward: a new release with the next number, before any other work; never a rollback (decided 7 Nov 2026).
- **Fewer releases, each carrying more** (decided 26 Nov 2026; guidelines 1.2): no release for every single
  fix or feature. Changes gather on `main` and go out together when a body of work is complete, as one
  candidate through the gate and the hub's family check. Only a data-loss, security or crash fault goes
  out on its own at once, with only that fix. Nothing known is left in a queue behind a release: a
  candidate takes every known fault and pending item this session can finish within a few days, and its
  message to the hub lists what was left out and why (the hub checks that list before its go).
- **Releases go out without asking the owner** (decided 23 Oct 2026; guidelines 1.2). Release when
  a body of work on `main` is ready:
  - this repo's checks pass;
  - the rigs this file asks for pass (on EmuTOS where the session has nothing else).

  Then give the owner the link in one line, with anything the owner has to do, and send the hub the link. The
  hub's checks (real TOS and NVDI, the configurations of AERA-Atari's standards/TEST-MATRIX.md) follow
  the release; a fault they find is fixed forward by a new release that comes before any other work.
  The owner's decisions still go to the owner first.
- **Who decides what** (decided 31 Oct 2026; the guidelines' "Who decides what"). The owner's part, put
  to the owner before the work as a decision with a short context:
  - new programs and ideas, their core capabilities, and how they work with the other programs;
  - the user experience: the look, the layout, the way through a task, the words, the icons, the
    defaults;
  - phases: work stays inside the approved phase; at its end, one phase report (what it set out
    to do, what was done with the release links, what is left, the next phase as a proposal), and
    the next phase starts when the owner says so;
  - priorities and conflicts between programs or sessions (through the hub, with its options and
    recommendation);
  - packages on the Pi and ports.

  How it is made is the team's, without asking: code, structure, shared code, tests, measurements,
  fixes, docs and releases inside an approved phase.
- **Only the hub tests interdependency and the family** (decided 8 Nov 2026). An app's own tests run the
  app alone: no other AERA program or accessory loaded, started or fetched for it (`getrelease.py`,
  `machines.py accs()` and `acc_all.py` stop outside AERA-Atari). What it does with another program is
  tested against a stand-in this repo owns; the real programs together are the hub's family checks.
  The app does test its own gateway code, from its `gateway/` copy (guidelines 1.2).
- **Every new source file starts with the SPDX line and copyright** (see any `.c` file); a generator
  writes them into the files it makes.
- **The name** reads "AERA | Erez Yaary" wherever it is given: copyright lines
  (`Copyright (C) 2026 AERA | Erez Yaary`), the About box, the help file's `@author`, the docs, and as
  the author of every commit: `git commit --author="AERA | Erez Yaary <yaary@me.com>"`, with Claude as
  the signing committer, so GitHub shows the commits as Verified (AERA-Atari,
  `standards/GITHUB-IDENTITY.md`).
- **The owner is not named as the one who asked or decided** anywhere on GitHub: release notes,
  commit messages, comments, docs, code comments, this file. Write "decided 22 Nov 2026" or what the
  program does and why, never "the owner asked" or "the owner, <date>" (AERA-Atari, `standards/GITHUB-IDENTITY.md`).
  The author and copyright lines keep "AERA | Erez Yaary". Old text is cleaned when next touched.
- **Never commit:**
  - real addresses from the owner's network: use `192.168.1.x`, `PI_IP`, `ATARI_IP`
  - passwords, session keys, `.KEY` / `.INF` files from a test run
  - photos that still carry EXIF/GPS data
  - anything the owner provides: the owner's files, logs, screenshots, share links or file IDs, measurements
    of the owner's machines, and no quote of the owner's words (`standards/GITHUB-IDENTITY.md`, Commits: a reported fault
    becomes a case made from scratch; a decision is written as "decided <date>" and what it is)
- **README:** keep the section order from the template (Highlights, Getting started, How it reaches the
  servers, Building, Source, Tests, License, family footer). Use US English (guidelines 1.8).

## EBackup

Folders and files of every Atari backed up to the Gateway's storage (decided 8 Dec 2026; guidelines section 8;
the approved design: https://claude.ai/artifact/Da2r1FbNvMtmKdzpNeAvpj, every recommendation in it approved).

- **Talking with the owner:** write only at a milestone (a release out, a phase done, a body of work finished), at
  an analysis's conclusion (what was found, the assessment, what the owner should do), or for a decision, with a
  short context; no intermediate steps or progress logs, the reply at the end of a turn included (decided 12 Dec
  2026; the guidelines' "Messages to the owner"). A turn woken by a background task, a rig's end, a monitor or another
  session's message that reaches none of these ends with no text at all: no "still running", "waiting for" or
  "nothing needs your decision" line, never the same status line twice, no summary of what was just checked. Messages to the hub (the AERA Orchestrator) are complete, with the evidence. Anything new a user
  sees (a word, a dialog, a default not in the design) goes to the owner through the hub first; the words and
  looks of the design's mock-ups are approved as they are.
- **What it does** (decided 8 Dec 2026):
  - backup sets: folders, things to leave out (`*.BAK *.TMP`), and when: by hand, daily at, every N hours, at start;
  - a file is copied when it is new, or its date or size differs from the last backup; an identical file (its
    size, date and time the Gateway's, in a version or a backup cut short) is Same and never marked anything else,
    in Compare as in a backup (decided 14 Dec 2026); without "Also compare date and size" the archive bit alone
    tells; the bit is cleared only once the Gateway has the file safe;
  - up to N versions on the Gateway (Settings, 5 by default), unchanged files shared between versions (hard-link
    snapshots); a file deleted on the Atari stays on the Gateway until its versions expire;
  - Compare marks each file and folder New, Changed, Deleted or Same; Restore takes a file, a folder, a set or
    an older version, to its place or to a folder, and asks before overwriting;
  - every Atari: ST (1 MB too), STE, TT, Falcon, MiNT/MagiC, and the FireBee in its own package. The 8-bit
    machines later, if wanted.
- **Program and accessory, option B** (as EMail and EMail check): EBACKUP.PRG does everything; a small
  EBACKUP.ACC (Desk entry `"  E-Backup"`) runs the schedule and the backups and shows the last and next backup,
  with Back up now, Stop and Open EBackup. One EBACKUP.INF, one backup at a time (common's twin hand-over). No
  accessory on 1 MB (guidelines 2.1): there the program backs up while open and at start. Where the system
  multitasks (MiNT with XaAES or N.AES, MagiC) the accessory runs the backup in parallel with everything else, the
  program included, and the program hands it the work rather than holding the window; on plain TOS it runs in
  short steps between other programs' events.
- **The words beyond the mock-ups** (decided 8 Dec 2026):
  - About box tagline: "Time travel for your files, on any Atari". The icon: the hub draws it.
  - Info line: "Gateway: ..., connected · 3 sets · 412 MB on the Gateway" (never "Pi", guidelines 7.3).
  - Menu bar: EBackup (About EBackup...) · File (Quit ^Q alone) · Edit (Select all ^A) · Backup (Back up now ^B,
    Compare ^D, Restore... ^R, Stop Undo, a line, New set... ^N, Edit set... ^I, Delete set... Del) · Options
    (Settings... ^,, Font... (decided 9 Dec 2026, as EFTP's), a line, Write a log) · Help (EBackup help, Keys...). No Window menu (one window).
  - Context menus: on a set Back up now, Compare, Restore..., a line, Edit set..., Delete set...; on a compared
    file or folder Restore... (also its double click).
  - Settings: General ("This Atari's name:", "Use the system file selector"), Backup (the mock-up's five),
    Gateway ("Through the Gateway:" Address and Port only: no Direct connection, in Settings or Options).
  - Alerts: "[3][The Gateway doesn't answer:|is it on?][ OK ]"; "[3][The Gateway's disk is full.|The backup
    stopped; what|was sent is kept.][ OK ]"; "[3][The Gateway refused the|backup:|<its words>][ OK ]";
    "[3][Not enough memory for|this set's list of files.][ OK ]"; "[2][Delete the set NAME?|Its backups stay on|the
    Gateway.][ Delete | Cancel ]" (Cancel the default); "[2][NAME is there already.|Replace it?][ Replace | Skip |
    Cancel ]" (Skip the default).
  - Status line: "Backed up Documents: 14 files, 2.3 MB" (with "; 1 left out (it kept changing)"), "Compared
    Documents: 2 new, 1 changed, 1 deleted", "Restored 3 files to C:\DOCS", "Backup of Documents stopped; what was
    sent is kept".
  - Gateway only in phase 1: backing up to a local drive was left out of it (no hard links on FAT, slow file
    creation on the stock machines) and comes in phase 2 (decided 9 Dec 2026).
- **Phases.** Phase 1 (approved 8 Dec 2026): the program and backupgate: backup sets, Back up now, Compare,
  Restore with versions, Settings (Backup, Gateway, General), the family's About box, help, keys, menus and
  progress bar; done with 0.1. Phase 2 (started 9 Dec 2026), in two releases:
  - 0.2, a local drive: each set backs up either to the Gateway or to a folder on a drive (a second partition, a
    USB or CF card), chosen in the set dialog ("Back up to: the Gateway / a folder"). The folder holds the latest
    backup as plain files; when a file changes or is deleted, its old copy is moved (Frename, the same drive) into
    a dated version folder, so a version costs only what changed and the Versions setting holds as on the Gateway.
    Compare and Restore work the same for both. Its words (decided 9 Dec 2026): "[3][D:\BACKUP\ can't be
    reached:|is the disk in?][ OK ]"; "[3][The disk D: is full.|The backup stopped; what|was sent is kept.][ OK ]";
    "[3][D:\BACKUP\ refused the|backup:|<its words>][ OK ]" (and "restore"); "[2][Delete the set NAME?|Its backups
    stay in|D:\BACKUP\.][ Delete | Cancel ]"; "[1][NAME isn't in|D:\BACKUP\ yet.][ OK ]"; "[1][Choose the folder
    to|back up to.][ OK ]"; the picker "Back up to", its empty list "No folder backed up to yet"; the info line
    " 3 sets · backed up to drives" when no Gateway is set; a set on a drive's second line "C:\DOCS, by hand, to
    D:\BACKUP" (Gateway sets unchanged).
  - 0.3, the accessory, the schedule (daily at, every N hours) and the parallel run under MiNT/MagiC. Its words
    (decided 9 Dec 2026): the accessory's window "E-Backup" with "Last: Docs, today 13:37" over "  12 files,
    16 KB, all safe" (or "Last: Docs, not done:" over the reason; "Last: none since the Atari started"), "Next:
    Docs, today 14:37" ("tomorrow 09:00", "12.12.26 18:00"; "Next: none: every set is by hand"), while one runs
    "Now: Docs... 42%" and a bar, the buttons Back up now, Stop, Open EBackup, OK; no About in the accessory; its
    Back up now backs up the set due next, one set at a time. Its alerts "[1][E-Backup has no sets yet:|make one
    in EBackup.][ OK ]", "[1][EBACKUP.PRG isn't where it|was. Start it once from|where it is now.][ OK ]",
    "[1][Couldn't start EBackup.][ OK ]"; a timed backup that failed: the notification "The backup of Docs|wasn't
    done: <reason>." (else that alert at the next opening). The program's status line in the parallel run:
    "Backing up Docs in E-Backup · 42%", "E-Backup stopped answering; Docs stays due".
    The status line shows the speed next to the time left, as EFTP's (decided 9 Dec 2026): "Backing up
    Documents: BUDGET.XLS · 62% · 1 min left · 41 KB/s", the tail always whole.

  Phase 1 is shaped to fit it:
  - the backup engine (`src/`) is a core in steps (`bgwork`), with no file open across an event call and its
    memory its own, so the accessory takes it as it is;
  - the engine has no GEM in it: it is built for this computer too and tested there (`make test`).
- **backupgate** (the Gateway's `backup` service, port 8980, standard Python only): its code is EBackup's, in
  `gate/backupgate.py` with `gate/test_backupgate.py` (`make gatetest`), against `gateway/`'s aeragate.py
  (read-only, `tools/sync-gateway.sh`). AERA-Gateway's session integrates and releases it, taking it with its
  `tools/sync-backup.sh` from a named commit here (as EUpdate's updategate and EVideo's videogate); never edited
  there. Its storage is a folder named at install (`/var/lib/backupgate` by default, another disk if given). It keeps each
  set's file list (size, date, checksum), so Compare is one answer, and serves restores. Its log names who backed
  up, never what. An EBackup release that needs a gateway change names that Gateway release and goes after it.
- **The archive bit** (measured 8 Dec 2026, `tests/hatari/archbit`, a real FAT floppy in A:): TOS 1.04, 1.62,
  3.06 and 4.04 set FA_ARCHIVE (0x20) when a file is created and when an existing file is written (Fopen 1 or 2
  and Fwrite), not on a read nor an open with no write; a rename leaves it as it was; Fdatime sets it on 1.04,
  1.62 and 3.06, not on 4.04. EmuTOS 1.4 does not set it when a file opened write-only (Fopen mode 1) is written.
  Hatari's emulated GEMDOS drive (C:) keeps no archive bit at all: rigs that test the bit use a FAT image. The
  date and size check makes EBackup right in every case.
- **Before pushing:** `make` with no warnings, `make test` (the engine on this computer, backupgate's tests).
  When the GEM side changes, the Hatari rigs in `tests/hatari/`.
- **A release** carries, in lowercase (guidelines 6.6), `ebackup.prg`, `ebackup.hyp`, `ebackup.ref` and the
  icons in `ebackup-x.y.zip`; `ebackup-x.y-firebee.zip` the same names, the program built for the ColdFire by
  `common/tools/mkfirebee.py`. No `tls.ovl`, `tls060.ovl` or certificates: EBackup makes no TLS connection (the
  Gateway is on the home network). Phase 2 adds `ebackup.acc` to both.
- **The guide before a release** (decided 12 Dec 2026; guidelines 1.2, the gate's step 1): a release goes out
  only with `docs/GUIDE.md` up to date. Check it against the candidate: every menu item, key, dialog, Settings
  row, alert and status line the user can meet, in the words on screen, and nothing that has changed or gone.
  The candidate's message to the hub says the guide was checked against it and names the commit. The hub gives
  no go without that line.
