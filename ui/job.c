/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * job.c - Back up now and Compare from the window: the engine (src/xfer.c)
 * a step a turn from the event loop, the status line and the family's
 * progress bar as it goes (guidelines 5.9, 6.3), the alerts and the last
 * words when it ends (decided 8 Dec 2026), and the info line's Gateway.
 * Restore (restore.c chooses what, and the version) runs here the same way.
 */
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "ui.h"
#include "conn.h"
#include "http.h"
#include "localgate.h"
#include "sched.h"
#include "progbar.h"
#include "util.h"
#include "../src/plat.h"

int running;
static short what;			/* C_BACKUP, C_COMPARE, C_RESTORE */
static RESTORE rjob;			/* Restore's */
static char rwhere[160];		/* where it restores to, for the last words */
static BACKUP job;			/* the job running, or the last Compare's (the right pane shows it) */
static short have_job;
static unsigned long started;
static BSET *job_set;
static unsigned long status_at;	/* the status line last drawn during a job (status_due) */

/* the folders of a set, as the walk takes them */
static const char *roots[MAXFOLDER];

/* the Gateway answered when last asked: 1 yes, 0 no, -1 not asked */
static short gate_ok = -1;
static long gate_bytes;

int job_can(short cmd)
{
	BSET *s = sets_chosen();
	switch (cmd) {
	case C_STOP: return running;
	case C_ABOUT: case C_HELP: case C_KEYS: return 1;
	case C_QUIT: case C_SETTINGS: case C_LOG: case C_NEWSET: return !running;
	case C_SELALL: return files_selected() >= 0 && have_job && !running && job.compare;
	case C_EDITSET: case C_DELSET: return !running && s;
	case C_BACKUP: case C_COMPARE: return !running && s && s->nfolder > 0 && (s->dest[0] || opt.gate[0]);
	case C_RESTORE: return !running && s && (s->dest[0] || opt.gate[0]);
	}
	return 0;
}

/* the info line: "Gateway: ADDRESS, connected  ·  3 sets  ·  412 MB on the Gateway" (decided 8 Dec 2026) */
static void info_line(void)
{
	char t[160], sz[24];
	if (!opt.gate[0]) {
		short i, local = 0;
		for (i = 0; i < nsets; i++)
			local |= sets[i]->dest[0] != 0;
		if (local) {
			/* sets on drives alone (decided 9 Dec 2026) */
			snprintf(t, sizeof(t), " %d set%s  \xF9  backed up to drives", nsets, nsets == 1 ? "" : "s");
			main_info_line(t);
		} else
			main_info_line(" Gateway: not set");		/* decided 8 Dec 2026 */
		return;
	}
	if (gate_ok == 0) {
		snprintf(t, sizeof(t), " Gateway: %s, not answering", opt.gate);	/* decided 8 Dec 2026 */
		main_info_line(t);
		return;
	}
	size_str(gate_bytes, sz, sizeof(sz));
	snprintf(t, sizeof(t), " Gateway: %s%s  \xF9  %d set%s  \xF9  %s on the Gateway", opt.gate,
		 gate_ok > 0 ? ", connected" : "", nsets, nsets == 1 ? "" : "s", sz);
	main_info_line(t);
}

void job_about_line(char *out, int n)
{
	char sz[24];
	size_str(gate_bytes, sz, sizeof(sz));
	if (gate_ok > 0)
		snprintf(out, n, "%d set%s  \xF9  %s on the Gateway", nsets, nsets == 1 ? "" : "s", sz);
	else
		snprintf(out, n, "%d set%s", nsets, nsets == 1 ? "" : "s");
}

/* how far the job running has got, for the iconified window */
static short last_pc = -1;

short job_percent(void)
{
	return running ? last_pc : -1;
}

void job_info(void)
{
	info_line();
}

/* one short question to the Gateway: is it there, and what this Atari's sets hold on it (3 s at most) */
void job_gateway_line(void)
{
	char url[200];
	SBUF body;
	HTTPREQ q;
	HTTPRESP rs;
	char err[100];
	gate_ok = -1;
	gate_bytes = 0;
	info_line();
	if (!opt.gate[0] || main_h <= 0)
		return;
	snprintf(url, sizeof(url), "http://%s:%u/v1/sets", opt.gate, opt.gateport);
	url_add(url, sizeof(url), "a", opt.atari);
	memset(&q, 0, sizeof(q));
	q.url = url;
	q.flags = HTTP_ANY;
	q.timeout_ms = 3000;
	sb_init(&body);
	busy(1);
	if (http_request(&q, &body, 1L << 16, &rs, err, sizeof(err)) && rs.status == 200) {
		/* a line a set: name TAB versions TAB last TAB files TAB bytes */
		char *p = body.s;
		gate_ok = 1;
		while (p && *p) {
			char *nl = strchr(p, '\n'), *tab = p;
			short k;
			for (k = 0; k < 4 && tab; k++)
				tab = strchr(tab + 1, '\t');
			if (tab)
				gate_bytes += strtol(tab + 1, 0, 10);
			p = nl ? nl + 1 : 0;
		}
	} else {
		gate_ok = 0;
	}
	busy(0);
	conn_stop = 0;
	sb_free(&body);
	info_line();
}

/* the piece a put sends: 8 KB on a 1 MB machine, 32 KB elsewhere (the guidelines' 6.5) */
static long piece_size(void)
{
	long st = (long)Malloc(-1L);
	return st < 600L * 1024 ? 8192L : 32768L;
}

static char skip[FOLDERLEN];
static unsigned long send_at;		/* when the sending began (0: not yet) */

void job_start(short cmd)
{
	BSET *s = sets_chosen();
	SCANSET walk;
	short i;
	if (!s || running)
		return;
	if (have_job) {
		files_show(0, 0);
		bk_free(&job);
		have_job = 0;
	}
	for (i = 0; i < s->nfolder; i++)
		roots[i] = s->folder[i];
	walk.roots = roots;
	walk.nroots = s->nfolder;
	walk.leaveout = s->leaveout;
	walk.datesize = opt.datesize;
	/* a set backed up to a folder on a drive never takes that folder in */
	str_copy(skip, s->dest, sizeof(skip));
	if (strlen(skip) > 3 && skip[strlen(skip) - 1] == '\\')
		skip[strlen(skip) - 1] = 0;
	walk.skip = skip[0] ? skip : 0;
	{
		unsigned short port;
		const char *base = set_base(s, &port);
		/* to a drive, a piece of 8 KB (read 2 KB a step on a 68000, 4 KB on a 68020 or better): its write
		   a step of its own */
		if (bk_begin(&job, base, port, opt.atari, s->name, &walk, opt.keep, opt.clearbit,
			     port ? piece_size() : 8192L)) {
			alert(1, "[3][Not enough memory for|this set's list of files.][ OK ]");
			bk_free(&job);
			return;
		}
	}
	job.compare = cmd == C_COMPARE;
	/* a piece read a part a step: 2 KB on a 68000, 4 KB on a 68020 or better (a step within a job's turn) */
	/* (2 KB, not 4, and 4, not 16: common's CRC-32 takes an 8 MHz ST some 17 ms a KB, and a stock Falcon's
	   turn with 16 KB was 70 ms, with 8 KB 55; 9 Dec 2026) */
	job.read_step = get_cookie(0x5F435055L) >= 20 ? 4096L : 2048L;
	eb_slice_ms = get_cookie(0x5F435055L) >= 20 ? 20 : 40;
	have_job = 1;
	job_set = s;
	what = cmd;
	running = 1;
	status_at = 0;
	conn_stop = 0;
	started = pf_ms();
	send_at = 0;
	menu_update();		/* (the toolbar's buttons from the next turn: main.c, toolbar_pending) */
}

/* the name at the end of a path */
static const char *base_name(const char *p)
{
	const char *b = strrchr(p, '\\');
	return b ? b + 1 : p;
}

/* the status line as a job goes, at most 4 times a second: the line and its bar drawn again took an 8 MHz ST
   30-45 ms, every turn of a job (8 Dec 2026) */

static int status_due(void)
{
	unsigned long now = pf_ms();
	if (status_at && now - status_at < 250)
		return 0;
	status_at = now;
	return 1;
}

/* the status line as the job goes: "Backing up Documents: BUDGET.XLS  ·  62%  ·  1 min left" (the design's) */
/* done of all as PB_FULL parts, in 32 bits whatever the sizes: all cut to KB first (a set of more than 134 MB
   took (done >> 6) * PB_FULL past 2^31, 9 Dec 2026) */
static short part_of(unsigned long done, unsigned long all)
{
	unsigned long per;
	if (!all || done >= all)
		return PB_FULL;
	per = (all >> 10) + 1;		/* the bytes a part holds, near enough */
	done /= per;
	return (short)(done >= PB_FULL ? PB_FULL - 1 : done);
}

static void progress(void)
{
	char t[120];
	short pc = -1;
	if (!status_due())
		return;
	if (job.state <= XS_SCAN) {
		/* decided 8 Dec 2026 */
		snprintf(t, sizeof(t), " %s %s: %ld folders", what == C_COMPARE ? "Comparing" : "Looking through",
			 job_set->name, job.scan.folders);
	} else if (job.state == XS_SEND && job.scan.send_bytes > 0) {
		unsigned long done = job.bytes_sent, all = job.scan.send_bytes, ms;
		char left[24] = "";
		if (!send_at)
			send_at = pf_ms();	/* the time left counts from the sending, not the walk before it */
		ms = pf_ms() - send_at;
		pc = part_of(done, all);
		if (done > 0 && done < all && ms > 5000) {
			/* the rate so far, then the rest at it: divided first, so nothing passes 2^32 (the seconds
			   gone times the bytes left did, and the time came out below 0, 9 Dec 2026) */
			unsigned long rate = done / (ms / 1000);
			long secs = rate ? (long)((all - done) / rate) : -1;
			if (secs < 0)
				;
			else if (secs >= 90)
				snprintf(left, sizeof(left), "  \xF9  %ld min left", (secs + 30) / 60);
			else
				snprintf(left, sizeof(left), "  \xF9  %ld s left", secs);
		}
		snprintf(t, sizeof(t), " Backing up %s: %s  \xF9  %d%%%s", job_set->name,
			 base_name(job.scan.f[job.fi < job.scan.nf ? job.fi : 0].path), (pc * 100) >> 10, left);
	} else {
		snprintf(t, sizeof(t), " Backing up %s", job_set->name);
	}
	main_status(t, pc);
}

static short counts_due, gateway_due, show_due;
static unsigned long sched_at;		/* when the schedule was last looked at (job_start_due) */

/* a timed set's failed backup, minutes (0 none), kept by the set's place (sets can be deleted: the name too) */
static struct {
	char name[32];
	long at;
} tried[MAXSET];

static long tried_at(const BSET *s)
{
	short i;
	for (i = 0; i < MAXSET; i++)
		if (tried[i].at && !strcmp(tried[i].name, s->name))
			return tried[i].at;
	return 0;
}

static void tried_set(const BSET *s, long at)
{
	short i, free_i = -1;
	for (i = 0; i < MAXSET; i++) {
		if (tried[i].at && !strcmp(tried[i].name, s->name)) {
			tried[i].at = at;
			return;
		}
		if (!tried[i].at && free_i < 0)
			free_i = i;
	}
	if (at && free_i >= 0) {
		str_copy(tried[free_i].name, s->name, sizeof(tried[free_i].name));
		tried[free_i].at = at;
	}
}

/* the Ver. column: what each file has on the Gateway (one question after a Compare) */
static void counts(void)
{
	char url[600], err[100];
	SBUF body;
	HTTPREQ q;
	HTTPRESP rs;
	set_url(job_set, "counts", url, sizeof(url));
	memset(&q, 0, sizeof(q));
	q.url = url;
	q.flags = HTTP_ANY;
	q.timeout_ms = 15000;
	sb_init(&body);
	if (gate_request(&q, &body, 1L << 20, &rs, err, sizeof(err)) && rs.status == 200)
		files_counts(sb_steal(&body));
	else
		files_counts(0);
	sb_free(&body);
	conn_stop = 0;
}

/* the job's end: the last words (decided 8 Dec 2026), an alert where it failed */
static void finished(int r)
{
	char t[140], sz[24];
	running = 0;
	if (r == 0 && what == C_COMPARE) {
		snprintf(t, sizeof(t), " Compared %s: %ld new, %ld changed, %ld deleted", job_set->name,
			 job.scan.count[SM_NEW], job.scan.count[SM_CHANGED], job.scan.count[SM_DELETED]);
		show_due = 1;		/* the pane made at the next quiet turn, then the Ver. column, then its rows */
	} else if (r == 0) {
		size_str(job.bytes_sent, sz, sizeof(sz));
		snprintf(t, sizeof(t), " Backed up %s: %ld files, %s", job_set->name, job.files_sent, sz);
		if (job.files_left_out)
			snprintf(t + strlen(t), sizeof(t) - strlen(t), "; %ld left out (it kept changing)",
				 job.files_left_out);
	} else if (job.error == XE_STOPPED) {
		snprintf(t, sizeof(t), " Backup of %s stopped; what was sent is kept", job_set->name);
		keys_flush();
	} else {
		t[0] = 0;
	}
	main_status(t, -1);
	{
		/* for the rigs (NATFEATS=1 alone, guidelines 6.5): how it ended */
		char n[320];
		snprintf(n, sizeof(n), "EBACKUP job %s r=%d error=%d sent=%ld left=%ld new=%ld changed=%ld same=%ld deleted=%ld "
			 "bytes=%lu ms=%lu|%s\n", what == C_COMPARE ? "compare" : "backup", r, job.error, job.files_sent,
			 job.files_left_out, job.scan.count[SM_NEW], job.scan.count[SM_CHANGED], job.scan.count[SM_SAME],
			 job.scan.count[SM_DELETED], job.bytes_sent, pf_ms() - started, t);
		nf_debug(n);
	}
	if (r < 0) {
		switch (job.error) {
		case XE_GATE: where_alert(job_set); break;
		case XE_FULL:
			if (job_set->dest[0])
				alert(1, "[3][The disk %.2s is full.|The backup stopped; what|was sent is kept.][ OK ]",
				      job_set->dest);
			else
				alert(1, "[3][The Gateway's disk is full.|The backup stopped; what|was sent is kept.][ OK ]");
			break;
		case XE_MEMORY: alert(1, "[3][Not enough memory for|this set's list of files.][ OK ]"); break;
		case XE_REFUSED:
		case XE_ANSWER:
			if (job_set->dest[0])
				alert(1, "[3][%s refused the|backup:|%s][ OK ]", set_where(job_set), job.why);
			else
				alert(1, "[3][The Gateway refused the|backup:|%s][ OK ]", job.why);
			break;
		}
	}
	if (what != C_COMPARE) {
		bk_free(&job);
		have_job = 0;
		PFTIME now;
		pf_now(&now);
		if (r == 0) {
			gateway_due = 1;	/* what the Gateway holds now: asked at the next quiet turn */
			/* the schedule counts from it (the accessory's too: EBACKUP.INF's LAST=) */
			job_set->last = sched_minutes(&now);
			tried_set(job_set, 0);
			store_save();
		} else if (job.error != XE_STOPPED)
			tried_set(job_set, sched_minutes(&now));
	}
	conn_stop = 0;
	menu_update();		/* (the toolbar's buttons from the next turn: main.c, toolbar_pending) */
}

RESTORE *job_restore_slot(void)
{
	return &rjob;
}

void job_restore(BSET *s, const char *where)
{
	job_set = s;
	what = C_RESTORE;
	status_at = 0;
	str_copy(rwhere, where, sizeof(rwhere));
	running = 1;
	conn_stop = 0;
	started = pf_ms();
	menu_update();		/* (the toolbar's buttons from the next turn: main.c, toolbar_pending) */
}

/* Restore as it goes: "Restoring Documents: BUDGET.XLS  ·  40%" (decided 8 Dec 2026) */
static void r_progress(void)
{
	char t[120];
	long done = rjob.bytes_done, all = rjob.bytes_total;
	short pc = all <= 0 ? PB_FULL : part_of((unsigned long)done, (unsigned long)all);
	last_pc = (short)((pc * 100) >> 10);
	if (!status_due())
		return;
	snprintf(t, sizeof(t), " Restoring %s: %s  \xF9  %d%%", job_set->name,
		 rjob.i < rjob.n ? base_name(rjob.it[rjob.i].dest) : "", (pc * 100) >> 10);
	main_status(t, pc);
}

static void r_finished(int r)
{
	char t[200];
	running = 0;
	if (r == 0) {
		snprintf(t, sizeof(t), " Restored %ld file%s%s%s", rjob.files_done, rjob.files_done == 1 ? "" : "s",
			 rwhere[0] ? " to " : "", rwhere);
		if (rjob.files_skipped)	/* decided 8 Dec 2026 */
			snprintf(t + strlen(t), sizeof(t) - strlen(t), "; %ld skipped", rjob.files_skipped);
	} else if (rjob.error == XE_STOPPED) {
		snprintf(t, sizeof(t), " Restore of %s stopped; %ld file%s restored", job_set->name, rjob.files_done,
			 rjob.files_done == 1 ? "" : "s");	/* decided 8 Dec 2026 */
		keys_flush();
	} else {
		t[0] = 0;
	}
	main_status(t, -1);
	{
		char n[260];
		snprintf(n, sizeof(n), "EBACKUP job restore r=%d error=%d done=%ld skipped=%ld|%s\n", r, rjob.error,
			 rjob.files_done, rjob.files_skipped, t);
		nf_debug(n);
	}
	if (r < 0) {
		switch (rjob.error) {
		case XE_GATE: where_alert(job_set); break;
		case XE_MEMORY: alert(1, "[3][Not enough memory for|this set's list of files.][ OK ]"); break;
		/* decided 8 Dec 2026 */
		case XE_DISK: alert(1, "[3][The Atari's disk refused|to write %s.][ OK ]", base_name(rjob.why)); break;
		case XE_REFUSED:
			if (job_set && job_set->dest[0])
				alert(1, "[3][%s refused the|restore:|%s][ OK ]", set_where(job_set), rjob.why);
			else
				alert(1, "[3][The Gateway refused the|restore:|%s][ OK ]", rjob.why);
			break;
		case XE_ANSWER: alert(1, "[3][A file came back different|from the one backed up:|it was not written.][ OK ]"); break;
		}
	}
	rs_free(&rjob);
	conn_stop = 0;
	menu_update();		/* (the toolbar's buttons from the next turn: main.c, toolbar_pending) */
}

static void r_step(void)
{
	int r = rs_step(&rjob);
	if (r == 2) {
		/* "[2][NAME is there already.|Replace it?][ Replace | Skip | Cancel ]", Skip the default (decided 8 Dec 2026) */
		short a = alert(2, "[2][%s is there already.|Replace it?][ Replace | Skip | Cancel ]",
				base_name(rjob.it[rjob.i].dest));
		rs_answer(&rjob, a == 1 ? RA_REPLACE : a == 2 ? RA_SKIP : RA_CANCEL);
		return;
	}
	if (r > 0) {
		r_progress();
		return;
	}
	r_finished(r);
}

void job_step(void)
{
	int r;
	if (!running)
		return;
	if (toolbar_pending()) {
		toolbar_redraw();	/* the buttons that changed at the start, one a turn, before the job goes on */
		return;
	}
	if (files_tick())
		return;
	if (what == C_RESTORE) {
		r_step();
		return;
	}
	r = bk_step(&job);
	if (r > 0) {
		progress();
		return;
	}
	finished(r);
}

void job_stop(void)
{
	conn_stop = 1;
	while (running)
		job_step();
}

/* "Back up when EBackup starts" and the sets backed up "at start" (the program's share of phase 1;
   the accessory's schedule is phase 2's) */
static short at_start_next = -1;

void job_at_start(void)
{
	at_start_next = 0;
}

/* the next set due at the start, once the job before has ended (main.c's loop asks) */
int job_start_due(void)
{
	if (show_due && !running) {
		show_due = 0;
		if (have_job && job.compare)
			files_show(&job.scan, &job.man);
		counts_due = 1;
		return 2;
	}
	if (counts_due && !running) {
		counts_due = 0;
		counts();
		return 2;
	}
	if (gateway_due && !running) {
		gateway_due = 0;
		job_gateway_line();
		return 2;
	}
	while (at_start_next >= 0 && at_start_next < nsets && !running) {
		BSET *s = sets[at_start_next++];
		if (opt.atstart || s->when == W_START) {
			sets_choose(s);
			job_start(C_BACKUP);
			return 1;
		}
	}
	/* the sets at their times while the program runs (phase 2: the accessory stands aside meanwhile, and
	   on a 1 MB machine there is none): looked at every 30 s */
	if (!running && pf_ms() - sched_at >= 30000UL) {
		PFTIME t;
		long now;
		short i;
		sched_at = pf_ms();
		pf_now(&t);
		now = sched_minutes(&t);
		for (i = 0; i < nsets; i++) {
			BSET c = *sets[i];
			if (c.when != W_DAILY && c.when != W_EVERY)
				continue;
			if (tried_at(sets[i]) > c.last)
				c.last = tried_at(sets[i]);	/* failed: at its next time, not again at once */
			if (sched_due(&c, now, 1)) {
				sets_choose(sets[i]);
				job_start(C_BACKUP);
				return 1;
			}
		}
	}
	return 0;
}

void set_url(const BSET *s, const char *what, char *url, long size)
{
	unsigned short port;
	const char *base = set_base(s, &port);
	if (port)
		snprintf(url, size, "http://%s:%u/v1/%s", base, port, what);
	else
		snprintf(url, size, "%s/v1/%s", base, what);
	url_add(url, size, "a", opt.atari);
	url_add(url, size, "s", s->name);
}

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
