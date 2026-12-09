/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * manifest.h - a backup set's last version as backupgate lists it
 * (GET /v1/manifest: gate/backupgate.py says the form), read once at the
 * start of a backup or a Compare and looked up by path for every file the
 * walk finds. The text is parsed in place: the paths stay where they came,
 * and one table of entries and one of hash slots are all it takes.
 */
#ifndef EB_MANIFEST_H
#define EB_MANIFEST_H

typedef struct {
	const char *path;		/* C:\DOCS\LETTER.TXT, as the Atari wrote it */
	long size;
	unsigned short date, time;	/* GEMDOS's */
	unsigned char attr;		/* without the archive bit */
	unsigned char seen;		/* the walk found it (else: Deleted) */
	unsigned long crc;
} MENT;

typedef struct {
	char version[24];		/* "2026-12-08_180000", "" for a set never backed up */
	MENT *e;
	long n;
	long *slot;			/* hash slots: index + 1, 0 empty */
	long mask;
	char *text;			/* the answer, owned: the paths point into it */
} MANIFEST;

/* text (len bytes, malloc'ed) taken over and parsed: 1, or 0 when it isn't
   a manifest or memory ran out (m empty, text freed) */
int man_parse(MANIFEST *m, char *text, long len);
/* called every 16 lines man_parse reads (a line took an 8 MHz ST some 1.5 ms), when set (localgate.c: the machine's turns in a long list) */
extern void (*man_turn)(void);
MENT *man_find(const MANIFEST *m, const char *path);
void man_free(MANIFEST *m);

#endif
