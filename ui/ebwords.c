/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * ebwords.c - a backup's alerts (decided 8 and 9 Dec 2026), the same from
 * EBACKUP.PRG and from EBACKUP.ACC when it runs a backup the user asked for.
 */
#include <string.h>
#include <stdio.h>
#include "../src/store.h"
#include "../src/xfer.h"
#include "conn.h"
#include "alert.h"
#include "util.h"
#include "ebwords.h"

const char *set_where(const BSET *s)
{
	static char w[32];
	long n;
	if (!s || !s->dest[0])
		return "the Gateway";
	n = (long)strlen(s->dest);
	/* an alert's line is 30 characters: a long folder's start and its end */
	if (n + 1 <= 26)
		snprintf(w, sizeof(w), "%s%s", s->dest, s->dest[n - 1] == '\\' ? "" : "\\");
	else
		snprintf(w, sizeof(w), "%.3s...%s\\", s->dest, s->dest + n - 18 + (s->dest[n - 1] == '\\'));
	return w;
}

void where_alert(const BSET *s)
{
	if (s && s->dest[0])
		alert(1, "[3][%s can't be reached:|is the disk in?][ OK ]", set_where(s));
	else
		alert(1, "[3][The Gateway doesn't answer:|is it on?][ OK ]");
}

void backup_alert(const BSET *s, int error, const char *why)
{
	switch (error) {
	case XE_GATE: where_alert(s); break;
	case XE_FULL:
		if (s->dest[0])
			alert(1, "[3][The disk %.2s is full.|The backup stopped; what|was sent is kept.][ OK ]", s->dest);
		else
			alert(1, "[3][The Gateway's disk is full.|The backup stopped; what|was sent is kept.][ OK ]");
		break;
	case XE_MEMORY: alert(1, "[3][Not enough memory for|this set's list of files.][ OK ]"); break;
	case XE_REFUSED:
	case XE_ANSWER:
		if (s->dest[0])
			alert(1, "[3][%s refused the|backup:|%s][ OK ]", set_where(s), why);
		else
			alert(1, "[3][The Gateway refused the|backup:|%s][ OK ]", why);
		break;
	}
}

/* where a backup's time went, in the log (Options > Write a log): the Gateway's exchanges (xfer.c's ex_log wrote one line
   each) and the disk, the same from the program and from the accessory (who: "EBACKUP", "EBACKACC") */
void log_job_times(const char *who, const BACKUP *job)
{
	char n[200];
	if (!conn_logfile[0])
		return;
	if (job->ex_n) {
		snprintf(n, sizeof(n), "%ld exchanges: sending %lu.%lu s, the answers %lu.%lu s, between them %lu.%lu s",
			 job->ex_n, job->ex_send / 1000, job->ex_send / 100 % 10, job->ex_answer / 1000,
			 job->ex_answer / 100 % 10, job->ex_gap / 1000, job->ex_gap / 100 % 10);
		conn_log(who, " -- ", n, (long)strlen(n));
	}
	if (job->opens) {
		/* and between them: the disk (a read, each a file's opening) and the CRC */
		snprintf(n, sizeof(n), "reading %lu.%lu s (%ld reads, the last %ld KB), the CRC %lu.%lu s, "
			 "the archive bits %lu.%lu s (%ld)",
			 job->rd_ms / 1000, job->rd_ms / 100 % 10, job->opens,
			 (job->io_step ? job->io_step : job->read_step) >> 10, job->crc_ms / 1000, job->crc_ms / 100 % 10,
			 job->bit_ms / 1000, job->bit_ms / 100 % 10, job->bits);
		conn_log(who, " -- ", n, (long)strlen(n));
	}
}

/* "42 KB/s", the speed so far (EFTP's, ui/queue.c); "" before there is one */
void speed_str(unsigned long bytes, unsigned long ms, char *out, int size)
{
	unsigned long bps;
	if (ms < 2000 || !bytes) {
		out[0] = 0;
		return;
	}
	/* bytes * 1000 would pass 2^32 past 4 MB: then by whole seconds */
	bps = bytes < 4000000UL ? bytes * 1000UL / ms : bytes / (ms / 1000UL);
	if (bps < 1024)
		snprintf(out, size, "%lu B/s", bps);
	else if (bps < 1024UL * 1024)
		snprintf(out, size, "%lu KB/s", bps / 1024);
	else
		snprintf(out, size, "%lu.%lu MB/s", bps / (1024UL * 1024), (bps % (1024UL * 1024)) * 10 / (1024UL * 1024));
}
