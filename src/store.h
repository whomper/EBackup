/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * store.h - EBackup's settings and backup sets, kept in EBACKUP.INF in the
 * boot drive's root (guidelines 6.1: phase 2's accessory reads the same
 * file) in EFTP's and EMail's way: [OPTIONS], then one [SET] part per
 * backup set, every setting with a note above it saying what it is and an
 * empty line after it, written only when a setting changed.
 */
#ifndef EB_STORE_H
#define EB_STORE_H

#define MAXSET    16
#define MAXFOLDER 8		/* a set's folders (or masks: C:\*.ACC) */
#define FOLDERLEN 128

/* when a set is backed up (the set dialog's choice, decided 8 Dec 2026) */
#define W_HAND  0		/* by hand */
#define W_DAILY 1		/* daily at hh:mm */
#define W_EVERY 2		/* every N hours */
#define W_START 3		/* at start */

typedef struct {
	char name[32];
	char folder[MAXFOLDER][FOLDERLEN];
	short nfolder;
	char leaveout[64];	/* "*.BAK *.TMP" */
	short when;		/* W_* */
	short at_h, at_m;	/* W_DAILY's time */
	short every;		/* W_EVERY's hours (1-99) */
	char dest[FOLDERLEN];	/* where it is backed up: "" the Gateway, else a folder on a drive ("D:\\BACKUP",
				   decided 9 Dec 2026: src/localgate.h) */
	long last;		/* its last backup, minutes from 1 Jan 2000 (sched.h; 0 never): LAST= */
} BSET;

typedef struct {
	char atari[33];		/* "This Atari's name": its sets on the Gateway (decided 8 Dec 2026) */
	short keep;		/* "Keep up to N versions" (1-99, 5) */
	short clearbit;		/* "Clear the archive bit" */
	short datesize;		/* "Also compare date and size" */
	short atstart;		/* "Back up when EBackup starts" */
	short askover;		/* "Ask before restoring over a file" */
	short sysfsel;		/* "Use the system file selector" (common's filepick_system) */
	char gate[64];		/* the Gateway's address */
	unsigned short gateport;	/* its backup service's port, 8980 */
	short log;		/* Options > Write a log (guidelines 6.5) */
	char program[160];	/* EBACKUP.PRG's path, written by it at its start: the accessory's Open EBackup */
	char folder[160];	/* FOLDER=: EBackup's own folder (the program's, where its log is), written by the program at its start
				   or chosen in the accessory's first-start ask (guidelines 6.1) */
	short accmemkb, accheapkb;	/* the accessory's memory: as it measured (ACCMEMKB=), or as set (ACCHEAPKB=) */
	short natfeats;		/* NATFEATS=1: the emulator's console, test rigs only (guidelines 6.5) */
	short main_x, main_y, main_w, main_h;	/* the window, 0 = not yet placed */
	short pane_w;		/* the sets pane's width */
	short font_id, font_pt;	/* the window's text font: VDI font id (1 = system) and size (Options > Font) */
	char font_name[34];	/* its name, as the INF keeps it (FONT=name,points); "System" for id 1 */
} OPT;

extern OPT opt;
extern BSET *sets[MAXSET];
extern short nsets;

/* the settings and sets from path (EBACKUP.INF; missing: the defaults).
   machine: the name "This Atari's name" starts with ("Falcon", "TT", "ST") */
void store_init(const char *path, const char *machine);
/* EBACKUP.INF written, only when something is not as read or last written:
   1 written, 0 nothing to write, < 0 it couldn't be */
int  store_save(void);
/* EBACKUP.INF saved in two turns (a program's, never an accessory's: the file stays open between them): 1 when
   another is to come, 0 done (or nothing to save) */
int  store_save_step(void);
BSET *set_new(void);		/* added at the end (0: MAXSET reached, or memory) */
void set_delete(BSET *s);

/* "daily 18:00", "every 4", "start", "hand" <-> a set's when */
void when_parse(BSET *s, const char *v);
void when_text(const BSET *s, char *out, int size);

/* the base its backups are asked of (xfer.h's, restore.h's): "file:D:\\BACKUP" with port 0 for a set on a
   drive, else the Gateway's address and port */
const char *set_base(const BSET *s, unsigned short *port);

#endif
