/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * scan.h - a backup set's folders walked in steps, each file marked New,
 * Changed, Same or Deleted against the set's last version (manifest.h).
 * Back up now and Compare both start with it: Compare shows the marks,
 * a backup sends the New and Changed files.
 *
 * A file is Changed when its archive bit is set, or (with "Also compare
 * date and size") its date, time or size differs from the last backup's
 * (decided 8 Dec 2026). TOS sets the bit when a file is made or written
 * in place (tests/hatari/archbit.py); the date and size catch what has no
 * bit: MiNT's ext2, Hatari's emulated drive, EmuTOS's write-only writes.
 *
 * The engine of phase 1 and of phase 2's accessory, so (guidelines 2.2):
 * - scan_step() does one folder: its listing read whole, in one go
 *   (fs_list: Fsfirst/Fsnext with the engine's own DTA), then its entries
 *   marked; a folder is never left half read across an event call, and no
 *   file is opened;
 * - its memory is malloc'ed (an accessory's comes from its own heap), the
 *   paths in blocks of 8 KB, never a malloc a file (guidelines, Speed);
 * - no GEM here: built for this computer too (tests/host).
 */
#ifndef EB_SCAN_H
#define EB_SCAN_H

#include "manifest.h"

/* one entry of a folder, as fs_list hands it */
typedef struct {
	const char *name;
	long size;
	unsigned short date, time;
	unsigned char attr;		/* FA_*: 0x10 a folder, 0x20 the archive bit */
} FSENT;

#define FA_RDONLY 0x01
#define FA_HIDDEN 0x02
#define FA_SYSTEM 0x04
#define FA_VOLUME 0x08
#define FA_DIR    0x10
#define FA_ARCH   0x20

/* the machine's side (atari/fs_tos.c; tests/host/fakefs.c): a folder's
   entries, "." and ".." and the volume label left out, each to fn (which
   gives 0 to go on). 0, or < 0 when the folder can't be read */
int fs_list(const char *dir, int (*fn)(void *u, const FSENT *e), void *u);
/* n bytes of path from off into buf: the bytes read (fewer at its end), < 0 when it can't be read. The file is
   opened, read and closed in the one call, unless fs_keep_open: then it is kept open after it, and the next
   read on from there reads on (no seek), and the same for fs_write; fs_close_all closes them, and every other
   fs_ call closes what it needs to. A program sets fs_keep_open; an accessory on a single-tasking TOS must not
   (its files belong to whichever program runs, and are gone when it ends) */
extern int fs_keep_open;
void fs_close_all(void);
long fs_read(const char *path, long off, void *buf, long n);
/* Restore's: n bytes into path at off, the file made at off 0 and opened,
   written and closed in the one call: the bytes written, < 0 an error */
long fs_write(const char *path, long off, const void *buf, long n);
/* the folders a file's path needs (C:\DOCS\SUB\X.TXT: C:\DOCS, then
   C:\DOCS\SUB), made where they are missing: 0, < 0 an error */
int fs_mkdirs(const char *file);
/* tmp put in dest's place (dest removed first, if it is there): 0, < 0 */
int fs_replace(const char *tmp, const char *dest);
/* the file's date and time, and its attributes (read-only, hidden, system) */
int fs_settime(const char *path, unsigned short date, unsigned short time);
int fs_setattr(const char *path, unsigned char attr);
int fs_remove(const char *path);
/* the local store's (localgate.c): a file moved on the same drive (Frename); an empty folder removed;
   is path a folder (a drive's root "D:" or "D:\" too)? */
int fs_rename(const char *from, const char *to);
int fs_rmdir(const char *dir);
/* one folder made (its parent there): 0, < 0 an error (there already, or no parent) */
int fs_mkdir(const char *dir);
int fs_isdir(const char *path);
/* fs_write, the file's date and time set before it is closed (a drive's last piece: one open, not two) */
long fs_write_dated(const char *path, long off, const void *buf, long n, unsigned short date, unsigned short time);

/* the file as it is now (its size, date, time and attributes in e, the name
   left 0): 0, or < 0 when it is gone */
int fs_stat(const char *path, FSENT *e);
/* the file's archive bit cleared, if it is still as the walk saw it (its
   size, date and time): 1 cleared, 0 it changed meanwhile (left set, so the
   next backup takes it again), < 0 an error. attr >= 0: its attributes as
   just seen (its last part's look, or the walk's), set at once with no look
   first (a look and a write cost a big partition's directory twice: 50 to
   550 ms a file, 14 Dec 2026); < 0: looked at first */
int fs_clear_archive(const char *path, long size, unsigned short date, unsigned short time, int attr);

/* the marks */
#define SM_SAME    0
#define SM_NEW     1
#define SM_CHANGED 2
#define SM_DELETED 3

typedef struct {
	char *path;			/* C:\DOCS\LETTER.TXT */
	long size;
	unsigned short date, time;
	unsigned char attr;
	unsigned char mark;		/* SM_* */
	unsigned short dir;		/* the path's folder, its first dir & SF_DIRLEN bytes ("C:\DOCS\"), and SF_FIRST
					   on the first file found in that folder: the pane shows a folder at a time
					   without reading the paths again (ui/files.c) */
} SFILE;

#define SF_DIRLEN 0x7fff
#define SF_FIRST  0x8000

/* how a set is walked: its roots ("C:\DOCS", a folder and everything in
   it; "C:\*.ACC", the files a mask takes in that folder alone) and what is
   left out ("*.BAK *.TMP": names of files and folders) */
typedef struct {
	const char *const *roots;
	int nroots;
	const char *leaveout;
	int datesize;			/* "Also compare date and size" */
	const char *skip;		/* a folder left out wherever it is met: the set's own backup folder on a
					   drive ("D:\\BACKUP", no last '\\'), so a set never backs its backups up; or 0 */
} SCANSET;

typedef struct {
	SCANSET set;
	MANIFEST *man;			/* the last version (empty: every file New) */
	char **stack;			/* folders still to read */
	int nstack, capstack;
	const char *mask;		/* the current root's file mask, or 0 */
	int root;			/* the next root to start */
	SFILE *f;			/* every file found, in the order found */
	long nf, capf;
	long count[4];			/* files by mark (Deleted: in the manifest, not found) */
	unsigned long send_bytes;	/* the New and Changed files' sizes (unsigned: two whole drives pass 2 GB) */
	long folders;			/* folders read */
	long unread;			/* folders that couldn't be read (a drive gone) */
	char last_unread[160];		/* the last of them */
	void *pool;			/* the paths' blocks, each starting with the one before */
	char *at;			/* where the next path goes in the newest */
	long left;			/* bytes free there */
	int done;
	int error;			/* SE_*: why scan_step gave -1 */
} SCAN;

#define SE_MEMORY 1			/* the UI says it in its words */

void scan_begin(SCAN *s, const SCANSET *set, MANIFEST *man);
/* called every 16 entries scan_step marks, when set (xfer.c: the machine's turns in a big folder) */
extern void (*scan_turn)(void);
/* one folder: 1 more to do, 0 done (the Deleted counted), -1 failed (error) */
int  scan_step(SCAN *s);
void scan_free(SCAN *s);

/* a file's mark, against its entry in the last version (0: none) */
int  scan_mark(const SCANSET *set, const MENT *m, const FSENT *e);

#endif
