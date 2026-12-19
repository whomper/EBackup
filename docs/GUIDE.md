# EBackup user guide

EBackup backs up the folders and files of your Atari to the Gateway's
storage on your home network, or to a folder on a drive of its own, and
brings them back. It copies only what changed since the last backup,
keeps several versions of each backup, shows what is new, changed or
deleted, and restores a file, a folder or a whole set, as it is now or as
it was.

## What you need

- An Atari: ST (a 1 MB ST too), STE, Mega ST/STE, TT, Falcon, or a
  FireBee, with TOS 1.04 or newer, EmuTOS, MagiC or MiNT, and a screen
  of at least 640×200 (ST medium)
- For backups to the Gateway: a TCP/IP stack (**STinG** on plain TOS,
  **MiNTnet** under FreeMiNT, or MagiC-Net) and the **AERA Gateway**
  1.93 or newer on your home network, with its backup service installed
  (1.88 to 1.92 work, more slowly: there each file goes in pieces, not as
  one stream):
  see [The Gateway](#the-gateway)
- For backups to a drive: a second partition, a USB or CF card, or any
  drive the Atari can write: see
  [Backing up to a drive](#backing-up-to-a-drive)
- Under TOS, Atari's `FOLDR100.PRG` in your `AUTO` folder, renamed for
  more room (`FOLDR400.PRG`): TOS keeps an entry for every folder a
  program has looked into, and a backup looks into many

## Installing

The files are in the latest release on EBackup's GitHub page
(github.com/whomper/EBackup/releases), in two packages with the same
names in them: `ebackup-x.y.zip` for the ST, STE, TT and Falcon, and
`ebackup-x.y-firebee.zip` for the FireBee, whose `EBACKUP.PRG` is built
for its ColdFire. Take the one for your Atari and copy `EBACKUP.PRG`
and `EBACKUP.HYP` into a folder of their own, on any drive. The help
file is found next to the program, or in ST-Guide's or HypView's folder.

For backups at their times, copy `EBACKUP.ACC` into the root of the
drive your Atari starts from (or MagiC's or XaAES's folder of
accessories) and start the Atari again: see
[The accessory](#the-accessory). The first time you open **E-Backup**
it asks where EBackup's folder is (see below); starting `EBACKUP.PRG`
once also tells it. On a 1 MB ST leave the accessory
out: there EBackup backs up while it is open.

EBackup keeps its settings in `EBACKUP.INF` in the root of the drive
your Atari started from, so that every copy of EBackup on that Atari
finds the same sets.

## The Gateway

The backups live on the Gateway, in a folder named when its backup
service is installed: the Gateway's own storage by default, or a disk of
your choice. On the Gateway, after updating it:

    sudo aera-gateway install backup
    sudo aera-gateway install backup --store /media/usb/backups

The folder must be on a Linux disk (ext4): the versions share the files
that did not change between them, and that needs a Linux disk. The
installer checks it and says so.

In EBackup, **Options > Settings > Gateway** takes the Gateway's
address and the port of its backup service (8980). Every Atari backs up
under its own name, set in **Settings > General**, so several Ataris
can share one Gateway.

The info line at the top of the window says whether the Gateway
answers, how many sets there are, and how much they hold on the
Gateway: "Gateway: 192.168.1.x, connected · 3 sets · 412 MB on the
Gateway".

## Backing up to a drive

A set can be backed up to a folder on a drive instead of the Gateway:
in the set's dialog, **Back up to: a folder**, and type the folder or
choose it with **...**. No network is needed for it.

The folder holds the newest backup as plain files, which you can open
from the desktop: `D:\BACKUP\DOCUMENT\LATEST\C\DOCS\LETTER.TXT`. When a
file changes or is deleted, its old copy is moved into the folder of
the version before (`V\00000003`), so each version takes only the room
of what changed, on any disk, FAT included. **Keep up to N versions**
holds here as on the Gateway.

With no Gateway set in **Settings**, the info line reads " 3 sets ·
backed up to drives".

EBackup never backs up its own backup folder, even when it is inside a
folder of the set. A drive keeps the names DOS gives files (8 letters,
a dot and 3): under MiNT, a file with a longer name on a disk that has
them can't be backed up to a FAT drive.

## Backup sets

A backup set is what is backed up together: up to 8 folders, the files
to leave out, and when. EBackup keeps up to 16 sets. **Backup > New set...** (^N) makes one,
**Edit set...** (^I) changes the chosen one, **Delete set...** (Del)
removes it from the list; its backups stay where they are.

The list on the left shows each set's name and, under it, its folders
and when it is backed up, on as many lines as the pane's width needs.

- **Name**: what the set is called, here and on the Gateway.
- **Folders**: **Add folder...** picks one; everything in it is backed
  up, folders inside it too. A name with `*` or `?` at the end, such as
  `C:\*.ACC`, takes only those files of that folder.
- **Leave out**: names of files and folders not to back up, with `*`
  and `?`, separated by spaces: `*.BAK *.TMP`.
- **Back up to**: **the Gateway**, or **a folder** on a drive (see
  [Backing up to a drive](#backing-up-to-a-drive)).
- **When**: **By hand**, **Daily at** a time, **Every** so many hours,
  or **At start** (when the Atari or EBackup starts); a time is from
  00:00 to 23:59, every 1 to 99 hours. The accessory
  keeps the times (see [The accessory](#the-accessory)); while EBackup
  is open, and on a 1 MB ST, EBackup keeps them itself. A time missed
  while the Atari was off is made up soon after it starts again.

## Backing up

Choose a set on the left and **Back up now** (^B). EBackup looks
through the set's folders, sends what changed, and says how it went in
the status line: "Backed up Documents: 14 files, 2.3 MB". While it runs,
the status line shows the file, how far it is, the time left and the
speed, "Backing up Documents: BUDGET.XLS · 62% · 1 min left · 41 KB/s",
with the progress bar. **Stop** (Undo) stops it;
what was sent is kept, and the next backup goes on from there.

A file is sent when it is new, or when its date or size is not what
the last backup has (**Settings > Backup > Also compare date and
size**, on by default). A file whose size, date and time are the
backup's is the same file and is not sent, its archive bit or not.
With **Also compare date and size** off, the archive bit alone tells
(TOS sets it when a file is written).

Once the Gateway has a file safe, EBackup clears its archive bit
(**Clear the archive bit**). A file that keeps changing while it is
read is left out of that backup, and the status line says so.

Each backup is a version on the Gateway. A version shares the files
that did not change with the one before, so it takes only the room of
what changed. **Keep up to N versions** (5 by default) sets how many
each set keeps; the oldest goes when there are more. A file deleted on
the Atari stays on the Gateway until the last version that has it goes.

## The accessory

`EBACKUP.ACC` is **E-Backup** in the Desk menu. It backs up the sets
that have a time (**Daily at**, **Every**, **At start**) in the
background, a minute after the Atari starts and whenever one is due,
while you use other programs. Under plain TOS it works in short steps
between the other programs' events, and only while the mouse and keys
rest. Under MagiC, or MiNT with XaAES or N.AES, it runs side by side
with everything.

Its window shows the last backup ("Last: Documents, today 13:37: 14
files, 2.3 MB, all safe", or why it wasn't done), the next one, and the
one running, with its bar:

- **Back up now**: starts the backup of the set due next, at once. The
  window stays open and shows it, "Now: Documents... 42%" with its bar,
  and the last backup again when it ends. **OK** closes the window; a
  backup running goes on.
- **Stop**: stops the backup running; what was sent is kept.
- **Open EBackup**: always there. It brings the program to the front
  when it runs, else it starts it (under MagiC or MiNT, or from a
  desktop that starts programs for others, such as Thing or Teradesk);
  where nothing can start it, or the program has moved, it says so.

When E-Backup doesn't know EBackup's folder (its first opening, or
the folder written in `EBACKUP.INF` is gone) it asks: **"Where is
EBackup's folder, with EBACKUP.PRG and its log? Or use C:\EBACKUP?"**
(or **"EBackup's folder is not at ... Show me where it is, or use
C:\EBACKUP?"**). **Locate...** opens the file selector, "EBackup's
folder: pick any file in it"; **Use C:** takes `EBACKUP` on the drive
your Atari starts from and makes it; **Cancel** opens no window and
saves nothing. The folder is kept as `FOLDER=` in `EBACKUP.INF`
(EBackup writes it too when it starts) and holds the log, the same file
for both.

A backup at its time that couldn't be done says so once: as a
notification where the system shows them, else when the window is next
opened. The set is tried again at its next time.

Under plain TOS the accessory stands aside while EBackup is open, and
EBackup keeps the times. Under MagiC or MiNT, **Back up now** in
EBackup hands the backup to the accessory, and the status line follows
it: "Backing up Documents in E-Backup · 42%". EBackup can be closed
meanwhile: the accessory finishes the backup. If the accessory stops
answering, EBackup says "E-Backup stopped answering; Documents stays
due", and the set is tried again at its next time.

## Compare

**Compare** (^D, or a double click on a set) shows the chosen set
beside its last backup, a folder at a time, on the right. Each file is:

- **New**: on the Atari, not yet backed up
- **Changed**: different from the last backup
- **Deleted**: in the last backup, no longer on the Atari
- **Same**: as backed up

A backup that was stopped before its end counts too: a file it already
sent, as the file is now, is Same, so Compare shows what is still left
to send (with the Gateway 1.97 or newer, and on a drive).

A folder says how many in it are not the same. Double click a folder
(or Return) to open it, `..` or Backspace to go up. **Ver.** is how many
versions of the backup (on the Gateway or in the drive's folder) have
the file.

## Restore

**Restore...** (^R) brings files back from the set's backups, on the
Gateway or in its folder on a drive:

- from the right pane, after a Compare: the files and folders selected
  there (Shift or Control adds to a selection, ^A selects all; a double
  click on a file opens its versions);
- from the sets on the left: the whole set.

The dialog lists the versions, newest first, with their date and size;
"on the Atari now" marks the version that is the file you have. Choose
one, then:

- **To its place**: where it was backed up from;
- **To a folder...**: into a folder you choose, keeping the folders
  below the one you were looking at (a whole set keeps its folders from
  the drive's root down).

When a file is there already, EBackup asks: **Replace**, **Skip**
(the default) or **Cancel** (**Settings > Backup > Ask before restoring
over a file**). A restored file has the date and attributes it was
backed up with, and each file is checked on arrival: a file that came
back different from the one backed up is not written. While it runs,
the status line reads "Restoring Documents: BUDGET.XLS · 40% · 41 KB/s".

## Settings

**Options > Settings...** (^,) has three pages:

- **General**: this Atari's name on the Gateway; **Use the system file
  selector** in place of the family's file dialog for Add folder and
  To a folder.
- **Backup**: **Keep up to N versions** (1 to 99), **Clear the archive
  bit**, **Also compare date and size**, **Back up when EBackup
  starts** (every set, as if each were At start), **Ask before
  restoring over a file**.
- **Gateway**: its address and port.

**Options > Font...** chooses the font of the window's text: the system
font, small or large, or a fixed-width GDOS font where NVDI or SpeedoGDOS
is installed. The menus, dialogs and buttons keep the system font.

**Options > Write a log** writes `EBACKUP.LOG` next to the program (the
accessory writes the same file, its lines marked `EBACKACC`: when it
starts, why it waits, which set is due, each backup's start and end,
and what its window was asked), for
finding out what went wrong. Each backup and restore ends with a line of
its time and speed.

## The menus

- **EBackup**: About EBackup...
- **File**: Quit (^Q)
- **Edit**: Select all (^A)
- **Backup**: Back up now (^B), Compare (^D), Restore... (^R), Stop
  (Undo); New set... (^N), Edit set... (^I), Delete set... (Del)
- **Options**: Settings... (^,), Font...; Write a log
- **Help**: EBackup help (Help), Keys...

## Keys

**Help > Keys...** shows them too.

| Key            | What it does                                  |
|----------------|-----------------------------------------------|
| ^B             | Back up now                                   |
| ^D             | Compare                                       |
| ^R             | Restore...                                    |
| Undo, Esc      | Stop                                          |
| ^N             | New set...                                    |
| ^I             | Edit set...                                   |
| Del            | Delete set...                                 |
| ^A             | Select all                                    |
| Return, double click | Compare a set, open a folder            |
| Backspace      | The folder up                                 |
| Tab            | The other pane                                |
| Insert         | The row's menu                                |
| F10            | The Hebrew keyboard                           |
| ^,             | Settings...                                   |
| ^Q, ^U         | Quit                                          |
| Help           | This guide                                    |

In dialogs, Tab, Space and the arrows reach every control; Return is
the default button and Undo is Cancel. A right click on a set or a
compared file gives its menu.

## When something goes wrong

- **"The Gateway doesn't answer: is it on?"**: the Gateway is off, not on
  the network, or the address or port in **Settings > Gateway** is not
  its own. The info line says "not answering" too.
- **"The Gateway's disk is full."**: the backup stopped; what was sent
  is kept. Lower **Keep up to N versions**, or give the backups a
  bigger disk.
- **"The Gateway refused the backup"** (or **"the restore"**): its words
  follow; a file name the Gateway can't keep, for instance.
- **"Documents isn't on the Gateway yet."** (or **"isn't in D:\BACKUP\
  yet."**): Compare or Restore on a set that was never backed up; back
  it up first.
- **"D:\BACKUP\ can't be reached: is the disk in?"**: a set backed up
  to a drive, and the drive or its folder isn't there (a card out, a
  partition not mounted).
- **"The disk D: is full."**: the backup to a drive stopped; what was
  sent is kept.
- **"D:\BACKUP\ refused the backup"** (or **"the restore"**): its words
  follow; the folder is locked or its disk refused a write.
- **"Not enough memory for this set's list of files."**: the set has
  more files than fit; split it into two sets.
- **"The Atari's disk refused to write"**: the disk is full or locked,
  during a restore.
- **"A file came back different from the one backed up: it was not
  written."**: a restored file didn't match its backup's check; the
  file on the Atari is left as it was. Try again, or another version.
- **"Where is EBackup's folder...?"** or **"EBackup's folder is not
  at ..."**: E-Backup doesn't know where EBackup is; see
  [The accessory](#the-accessory).
- **"E-Backup has no sets yet: make one in EBackup."**: the accessory
  has nothing to back up; make a set in EBackup.
- **"EBACKUP.PRG isn't where it was."**: the program was moved; start
  it once from its new place, and **Open EBackup** finds it again.
- **"Couldn't start EBackup."**: the system wouldn't start it; start it
  from the desktop.
- **"EBACKUP.PRG is for the FireBee."** (or **"for the ST, TT and
  Falcon"**, and the same for `EBACKUP.ACC`): the other package's file;
  install the package for your Atari (see [Installing](#installing)).
- **"EBackup can't open its screen: the VDI has no memory for it."**:
  the accessories hold the memory; load fewer, or add memory.
- **"EBackup has crashed"**: what happened is in `CRASH.LOG`, in
  EBackup's folder; it helps to send it with a report.
- The set's dialog and **Settings** say what they need: "The set needs
  a name.", "Choose the folder to back up to.", "A set has up to 8
  folders.", "There are 16 sets already.", "A time from 00:00 to
  23:59.", "Every 1 to 99 hours.", "Keep 1 to 99 versions.", "The port
  is a number from 1 to 65535."

## EBACKUP.INF

EBackup's settings and sets, in the root of the drive the Atari started
from. It is plain text with a note before each line, written by
EBackup; there is no need to edit it.
