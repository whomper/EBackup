/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * xfer.h - a backup set backed up to the Gateway's backup service
 * (backupgate, gate/backupgate.py), a step at a time: the program's Back up
 * now, and phase 2's accessory as it is (decided 8 Dec 2026).
 *
 * The steps, each one request to the Gateway at most (common's http.c,
 * whose waits give the machine its turns through pf_idle):
 *   the set's last version (one answer: its manifest)
 *   the set's folders, a folder a step (scan.h): what is New and Changed
 *   begin: the files the Gateway has safe already from a backup cut short
 *   each file a piece a step: read (opened and closed in the step), its
 *     CRC-32 taken as it goes (common's crc32.c), sent; the last piece with
 *     its CRC; "safe" back, and only then the archive bit cleared, where
 *     the file is still as it was seen. To backupgate 1.3 or later each
 *     file is one request, its body read a part a step and handed to the
 *     network at once, the CRC the Gateway's
 *   the list of every file now in the set, in pieces
 *   commit: the version made; the files the Gateway still misses sent
 *     and commit asked again
 * A file that changes while it is read is read again from its start, once;
 * changing again, it is left out of this backup (and counted).
 *
 * No GEM here: built for this computer too (tests/itest.py, against a real
 * backupgate). Its memory: one piece buffer, the manifest, the walk.
 */
#ifndef EB_XFER_H
#define EB_XFER_H

#include "manifest.h"
#include "scan.h"
#include "util.h"

/* where it is */
#define XS_MANIFEST 0
#define XS_SCAN     1
#define XS_BEGIN    2
#define XS_SEND     3
#define XS_LIST     4
#define XS_COMMIT   5
#define XS_DONE     6
#define XS_FAILED   7
#define XS_PARTIAL  8	/* Compare: what a backup cut short has safe, Same where identical */

/* why it failed: the UI says it in its words */
#define XE_NONE     0
#define XE_GATE     1	/* the Gateway doesn't answer */
#define XE_REFUSED  2	/* it answered with a refusal (status, its text in why) */
#define XE_FULL     3	/* the Gateway's disk is full */
#define XE_MEMORY   4
#define XE_ANSWER   5	/* an answer that isn't what was asked for */
#define XE_STOPPED  6	/* the user stopped it */

typedef struct {
	/* given */
	char base[200];			/* "http://192.168.1.x:8980" */
	char atari[33], set[32];
	SCANSET walk;
	short keep;
	short clearbit;
	long piece;			/* bytes a put: 8 KB on a 1 MB ST, up to 32 KB elsewhere */
	short compare;			/* Compare: the last version and the walk, nothing sent */
	/* where it is */
	int state;
	MANIFEST man;			/* the last version */
	MANIFEST safe;			/* begin's: safe already */
	SCAN scan;
	long fi;			/* the file being sent (scan.f's index) */
	long off;			/* how far into it */
	unsigned long crc;		/* of what was sent of it */
	short tries;			/* reads of this file begun (a file that changes: twice) */
	short have;			/* the piece read and checked, or the list's part made: sent at the next step */
	long rd;			/* how much of the piece is CRC-checked so far */
	long io;			/* how much of it is read so far (one open a read: io_step at most) */
	long io_step;			/* a read's size, to the disk's pace: doubled up to IO_MOST while a read is
					   quick, halved down to read_step when one is slow (0: read_step) */
	unsigned long rd_ms, crc_ms;	/* the time in all spent reading and CRC-checking, for the log */
	unsigned long bit_ms, rd_at;	/* the time clearing archive bits; rd_ms when the file began */
	long bits;			/* the archive bits cleared (or tried) */
	short cmp_asked;		/* Compare: the backup cut short asked about */
	long cmp_i;			/* and the files marked against it so far */
	long opens;			/* the reads (each a file's opening) */
	long read_step;			/* the most a step reads of it (0: the whole piece; the UI's, by the CPU) */
	char *list;			/* the list's part made (send_list), its length */
	long list_len;
	short list_first;		/* that part is the list's first */
	SBUF lpart;			/* the part being made, a slice of lines a step (send_list) */
	short lmaking;			/* lpart holds lines not yet sent */
	unsigned char *skip;		/* per file: 1 left out (it kept changing) */
	long li;			/* the list: the next file to put in it */
	short rounds;			/* commits asked */
	char *buf;
	/* what it did */
	long files_sent, files_left_out, bits_kept;
	unsigned long bytes_sent;	/* (unsigned: a set of whole drives passes 2 GB) */
	unsigned long bytes_safe;	/* the files a backup cut short had safe already: done, for the progress */
	char version[24];		/* the version made */
	/* why it failed */
	int error;			/* XE_* */
	int status;			/* the Gateway's HTTP status, where it answered */
	/* each exchange with the Gateway, timed for the log (Write a log): ms in all spent sending, waiting for the
	   answer, and between one exchange and the next (reading, the CRC, GEM's turns), and how many */
	unsigned long ex_send, ex_answer, ex_gap, ex_end;
	long ex_n;
	/* two pieces in flight (common's http_send, http_recv): to the Gateway, a piece is sent before the last one's
	   answer is read, so the next piece is read while the network carries this one */
	short pipe;			/* on: the Gateway's (not a drive's) */
	short pend;			/* a piece sent whose answer is still to read */
	short p_last;			/* it was its file's last */
	long p_fi, p_n;			/* its file (scan.f[]) and its length */
	unsigned long p_t0, p_sent;	/* when its sending began and ended */
	/* each file sent whole, as one request (backupgate 1.3, EBackup 0.9): read a part a step and handed to the
	   network at once, no CRC on the Atari (the Gateway takes it as the file comes); an older Gateway, pieces */
	short stream;			/* on: the Gateway is 1.3 or later */
	short hello;			/* its version asked */
	long p_size;			/* the file in flight's size, for the log */
	unsigned long p_rd;		/* and its reading's time */
	long part;			/* a whole file's part read and not yet handed over (the step after its read) */
	long part_at;			/* how much of it is handed over */
	char why[160];			/* its words, or http.c's */
} BACKUP;

/* gate: the Gateway's address and port; 0, or XE_MEMORY */
int  bk_begin(BACKUP *b, const char *gate, unsigned short port, const char *atari, const char *set,
	      const SCANSET *walk, short keep, short clearbit, long piece);
/* Compare rather than back up: bk_begin, then b->compare = 1 before the first step */
/* one step: 1 more to do, 0 done (b->version), -1 failed (b->error) */
int  bk_step(BACKUP *b);
void bk_free(BACKUP *b);

/* the most the engine works between the machine's turns, ms: 40 on a 68000 (a job's turn 100), 20 on a
   68020 or better (50); the UI sets it by the CPU */
extern unsigned short eb_slice_ms;

/* the request path's value, percent-encoded (the Atari's bytes kept: %XX) */
void url_add(char *out, long size, const char *key, const char *value);

#endif
