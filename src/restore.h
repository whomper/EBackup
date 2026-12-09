/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * restore.h - files of a version brought back from the Gateway, a step at a
 * time (decided 8 Dec 2026: a file, a folder, a set or an older version, to
 * its place or to a folder, asking before it writes over a file).
 *
 * The UI gives the files (rs_add: where each is on the Gateway, where it
 * goes, its size, date, time, attributes and CRC-32, from the version's
 * manifest or history); then each step, one request at most:
 *   a file's first step: where it would write over a file that is there, and
 *     asking is on, rs_step stops at RS_ASK until rs_answer says Replace,
 *     Skip or Cancel; else its folders are made;
 *   a piece of it fetched (GET with Range) and written to a temporary file
 *     beside it (opened, written and closed in the step: no file open across
 *     an event call), its CRC taken as it comes;
 *   its last piece: the CRC checked, the file put in its place, its date,
 *     time and attributes as they were backed up (so Compare says Same).
 * Built for this computer too (make itest).
 */
#ifndef EB_RESTORE_H
#define EB_RESTORE_H

typedef struct {
	char *src;			/* on the Gateway: C:\DOCS\X.TXT */
	char *dest;			/* on the Atari: the same, or under the folder chosen */
	long size;
	unsigned short date, time;
	unsigned char attr;
	unsigned long crc;
} RITEM;

#define RS_RUN    0
#define RS_ASK    1		/* waiting for rs_answer: it->dest is there */
#define RS_DONE   2
#define RS_FAILED 3

#define RA_REPLACE 1
#define RA_SKIP    2
#define RA_CANCEL  3

typedef struct {
	char base[200], atari[33], set[32], version[24];
	short askover;
	long piece;
	RITEM *it;
	long n, cap;
	void *pool;
	char *at;
	long left;
	int state;
	long i, off;
	unsigned long crc;
	short asked;			/* this file's question answered: write over it */
	char tmp[260];
	long files_done, files_skipped, bytes_done, bytes_total;
	int error;			/* xfer.h's XE_*, and XE_DISK below */
	int status;
	char why[160];
} RESTORE;

#define XE_DISK 7			/* the Atari's disk refused a write (full, locked) */

int  rs_begin(RESTORE *r, const char *gate, unsigned short port, const char *atari, const char *set,
	      const char *version, short askover, long piece);
int  rs_add(RESTORE *r, const char *src, const char *dest, long size, unsigned short date, unsigned short time,
	    unsigned char attr, unsigned long crc);
/* 1 more to do, 2 asking (RS_ASK), 0 done, -1 failed (r->error) */
int  rs_step(RESTORE *r);
void rs_answer(RESTORE *r, int answer);
void rs_free(RESTORE *r);

#endif
