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
#include "tosflush.h"
#include "conn.h"
#include "http.h"
#include "localgate.h"
#include "sched.h"
#include "progbar.h"
#include "util.h"
#include "ebtwin.h"
#include "../src/plat.h"

int running;
static short what;			/* C_BACKUP, C_COMPARE, C_RESTORE */
static RESTORE rjob;			/* Restore's */
static char rwhere[160];		/* where it restores to, for the last words */
static BACKUP job;			/* the job running, or the last Compare's (the right pane shows it) */
static short have_job;
static unsigned long started;
static BSET *job_set;
static short acc_job;			/* the backup running is EBACKUP.ACC's: its EB_STATE drives the line */
static unsigned long status_at;	/* the status line last drawn during a job (status_due) */
static short status_owed;		/* a step took its slice: the status line in the next turn */

/* the folders of a set, as the walk takes them */
static const char *roots[MAXFOLDER];

/* the Gateway answered when last asked: 1 yes, 0 no, -1 not asked */
static short gate_ok = -1;
static unsigned long gate_kb;		/* what this Atari's sets hold on the Gateway, in KB (bytes passed 2 GB) */

int job_can(short cmd)
{
	BSET *s = sets_chosen();
	switch (cmd) {
	case C_STOP: return running;
	case C_ABOUT: case C_HELP: case C_KEYS: return 1;
	case C_QUIT: return !running || acc_job;	/* the accessory's backup carries on without the program */
	case C_SETTINGS: case C_FONT: case C_LOG: case C_NEWSET: return !running;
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
	size_kb_str(gate_kb, sz, sizeof(sz));
	snprintf(t, sizeof(t), " Gateway: %s%s  \xF9  %d set%s  \xF9  %s on the Gateway", opt.gate,
		 gate_ok > 0 ? ", connected" : "", nsets, nsets == 1 ? "" : "s", sz);
	main_info_line(t);
}

void job_about_line(char *out, int n)
{
	char sz[24];
	size_kb_str(gate_kb, sz, sizeof(sz));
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

/* a byte count as the Gateway writes it, in KB: read a digit at a time, as a set passes the 2 GB a long holds
   (strtol stopped there, and the sets' sum went below 0, 16 Dec 2026) */
static unsigned long kb_of(const char *p)
{
	unsigned long kb = 0, lo = 0;
	while (*p >= '0' && *p <= '9') {
		lo = lo * 10 + (unsigned long)(*p++ - '0');
		kb = kb * 10 + (lo >> 10);
		lo &= 1023;
	}
	return kb + (lo >= 512);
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
	gate_kb = 0;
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
				gate_kb += kb_of(tab + 1);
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

/* ---------------- the accessory's backups (ebtwin.h) ---------------- */

static short counts_due, gateway_due, show_due, save_due;

static short acc_ap = -1;		/* its ap_id */
static short acc_stop_sent;
static unsigned long acc_heard;	/* its last EB_STATE */
static void tried_set(const BSET *s, long at);

/* EBACKUP.ACC where it backs up alongside (a multitasking system): its ap_id, else -1. The AES knows it by
   its file's name, the program's too ("EBACKUP"): the accessory of that name appl_search lists */
static short acc_find(void)
{
	short id, type, mode = APP_FIRST, i;
	char n[10];
	if (!eb_parallel())
		return -1;
	memset(n, 0, sizeof(n));
	while (appl_search(mode, n, &type, &id)) {
		mode = APP_NEXT;
		for (i = 0; i < 8 && n[i] && n[i] != ' '; i++)
			n[i] = (char)(n[i] >= 'a' && n[i] <= 'z' ? n[i] - 32 : n[i]);
		n[i] = 0;
		if (id != ap_id && (type & APP_ACCESSORY) && !strcmp(n, "EBACKUP"))
			return id;
		memset(n, 0, sizeof(n));
	}
	return -1;
}

static void acc_post(short type, short a)
{
	short m[8];
	memset(m, 0, sizeof(m));
	m[0] = type;
	m[1] = ap_id;
	m[3] = a;
	appl_write(acc_ap, 16, m);
}

static short set_place(const BSET *s)
{
	short i;
	for (i = 0; i < nsets && sets[i] != s; i++)
		;
	return i < nsets ? i : -1;
}

/* the job as the accessory's: the menus as for any job, the line from its EB_STATE */
static void acc_adopt(BSET *s)
{
	char t[100];
	what = C_BACKUP;
	job_set = s;
	running = 1;
	acc_job = 1;
	acc_stop_sent = 0;
	acc_heard = pf_ms();
	last_pc = -1;
	snprintf(t, sizeof(t), " Backing up %s in E-Backup", s->name);
	main_status(t, -1);
	menu_update();
}

/* Back up now where EBACKUP.ACC runs alongside: handed to it (decided 8 Dec 2026), 1 when it was */
static int acc_hand(BSET *s)
{
	short k = set_place(s);
	if (k < 0 || (acc_ap = acc_find()) < 0)
		return 0;
	store_save();		/* the set as the program has it: the accessory reads EBACKUP.INF again */
	acc_post(EB_RUN, k);
	acc_adopt(s);
	return 1;
}

int job_remote(void)
{
	return running && acc_job;
}

/* the accessory gone quiet (5 s) or gone: the job taken back, the set still due */
static void acc_lost(void)
{
	char t[100];
	running = 0;
	acc_job = 0;
	snprintf(t, sizeof(t), " E-Backup stopped answering; %s stays due", job_set->name);
	main_status(t, -1);
	nf_debug("EBACKUP acc lost\n");
	conn_stop = 0;
	menu_update();
}

static void acc_step(void)
{
	if (conn_stop && !acc_stop_sent) {
		acc_stop_sent = 1;
		acc_post(EB_STOP, 0);
	}
	if (pf_ms() - acc_heard >= EB_HEARD_MS || acc_find() != acc_ap)
		acc_lost();
}

int job_message(const short *msg)
{
	short k, st;
	char t[140], sz[24];
	unsigned long files, kb;
	if (msg[0] != EB_STATE)
		return 0;
	if (msg[1] != acc_find())
		return 1;		/* only from the twin found */
	k = (short)((unsigned short)msg[3] >> 8);
	st = msg[3] & 0xFF;
	if (k >= nsets)
		return 1;
	files = ((unsigned long)(unsigned short)msg[4] << 16) | (unsigned short)msg[5];
	kb = ((unsigned long)(unsigned short)msg[6] << 16) | (unsigned short)msg[7];
	if (st != EBS_RUN) {
		/* its end: LAST= the accessory wrote, so that the program's own save keeps it */
		PFTIME now;
		pf_now(&now);
		if (st == EBS_DONE) {
			sets[k]->last = sched_minutes(&now);
			tried_set(sets[k], 0);
		} else if (st == EBS_FAILED)
			tried_set(sets[k], sched_minutes(&now));
	}
	if (running && !acc_job)
		return 1;		/* a job of the program's own: its line stays */
	if (!running) {
		if (st != EBS_RUN)
			return 1;
		acc_ap = msg[1];
		acc_adopt(sets[k]);	/* a timed backup, or one running as EBackup opened */
	}
	acc_heard = pf_ms();
	if (st == EBS_RUN) {
		short pc = (short)(((long)msg[4] << 10) / 1000);
		if (pc > PB_FULL)
			pc = PB_FULL;
		if (pc == last_pc)
			return 1;
		last_pc = pc;
		snprintf(t, sizeof(t), " Backing up %s in E-Backup  \xF9  %d%%", job_set->name, (pc * 100) >> 10);
		main_status(t, pc);
		return 1;
	}
	running = 0;
	acc_job = 0;
	t[0] = 0;
	if (st == EBS_DONE) {
		size_str((long)(kb << 10), sz, sizeof(sz));
		snprintf(t, sizeof(t), " Backed up %s: %ld files, %s", job_set->name, (long)files, sz);
		gateway_due = 1;
	} else if (st == EBS_STOPPED)
		snprintf(t, sizeof(t), " Backup of %s stopped; what was sent is kept", job_set->name);
	main_status(t, -1);
	{
		char n[120];
		snprintf(n, sizeof(n), "EBACKUP acc %s st=%d files=%lu kb=%lu\n", job_set->name, st, files, kb);
		nf_debug(n);
	}
	conn_stop = 0;
	menu_update();
	return 1;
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
	if (cmd == C_BACKUP && acc_hand(s))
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

/* "42 KB/s", the speed so far (EFTP's, ui/queue.c); "" before there is one */
static void speed_str(unsigned long bytes, unsigned long ms, char *out, int size)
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

/* the status line as head and tail: the tail ("  ·  62%  ·  1 min left  ·  42 KB/s") always whole, the head
   (" Backing up Documents: BUDGET.XLS") cut to what the line has room for */
static void head_tail(char *t, int size, const char *head, const char *tail)
{
	int cols = main_status_cols(), tl = (int)strlen(tail), room = cols - tl;
	if (room < 12)
		room = 12;
	if (room > size - tl - 1)
		room = size - tl - 1;
	snprintf(t, size, "%.*s%s", room, head, tail);
}

/* a job's end in the log (Options > Write a log): its words, how long it took, and its speed */
static void log_end(const char *words, unsigned long bytes, unsigned long ms)
{
	char n[200], sp[16];
	if (!words[0])
		return;
	speed_str(bytes, ms, sp, sizeof(sp));
	snprintf(n, sizeof(n), "%s in %lu:%02lu%s%s%s", words + (words[0] == ' '), ms / 60000UL, ms / 1000UL % 60,
		 sp[0] ? " (" : "", sp, sp[0] ? ")" : "");
	conn_log("EBACKUP", " -- ", n, (long)strlen(n));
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
		/* the files a backup cut short had safe count as done (a backup that goes on doesn't open at 0%), the
		   time left from this run's rate */
		unsigned long sent = job.bytes_sent, done = sent + job.bytes_safe, all = job.scan.send_bytes, ms;
		char left[24] = "";
		if (!send_at)
			send_at = pf_ms();	/* the time left counts from the sending, not the walk before it */
		ms = pf_ms() - send_at;
		pc = part_of(done, all);
		char head[100], tail[64], sp[16];
		if (sent > 0 && done < all && ms > 5000) {
			/* the rate so far, then the rest at it: divided first, so nothing passes 2^32 (the seconds
			   gone times the bytes left did, and the time came out below 0, 9 Dec 2026) */
			unsigned long rate = sent / (ms / 1000);
			long secs = rate ? (long)((all - done) / rate) : -1;
			if (secs < 0)
				;
			else if (secs >= 90)
				snprintf(left, sizeof(left), "  \xF9  %ld min left", (secs + 30) / 60);
			else
				snprintf(left, sizeof(left), "  \xF9  %ld s left", secs);
		}
		/* the speed next to the time (as EFTP's, decided 9 Dec 2026) */
		speed_str(sent, ms, sp, sizeof(sp));
		snprintf(head, sizeof(head), " Backing up %s: %s", job_set->name,
			 base_name(job.scan.f[job.fi < job.scan.nf ? job.fi : 0].path));
		snprintf(tail, sizeof(tail), "  \xF9  %d%%%s%s%s", (pc * 100) >> 10, left, sp[0] ? "  \xF9  " : "", sp);
		head_tail(t, sizeof(t), head, tail);
	} else {
		snprintf(t, sizeof(t), " Backing up %s", job_set->name);
	}
	main_status(t, pc);
}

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
	if (what != C_COMPARE && job_set->dest[0])
		tos_flush(job_set->dest);	/* the store's last renames on its disk (EmuTOS holds them: 12 Dec 2026) */
	if (what != C_COMPARE) {
		log_end(t, job.bytes_sent, send_at ? pf_ms() - send_at : pf_ms() - started);
		if (job.ex_n) {
			/* where the time went, the Gateway's exchanges (xfer.c's ex_log, one line each above) */
			char n[200];
			snprintf(n, sizeof(n), "%ld exchanges: sending %lu.%lu s, the answers %lu.%lu s, between them %lu.%lu s",
				 job.ex_n, job.ex_send / 1000, job.ex_send / 100 % 10, job.ex_answer / 1000,
				 job.ex_answer / 100 % 10, job.ex_gap / 1000, job.ex_gap / 100 % 10);
			conn_log("EBACKUP", " -- ", n, (long)strlen(n));
		}
		if (job.opens) {
			/* and between them: the disk (a read, each a file's opening) and the CRC */
			char n[160];
			snprintf(n, sizeof(n), "reading %lu.%lu s (%ld reads, the last %ld KB), the CRC %lu.%lu s, "
				 "the archive bits %lu.%lu s (%ld)",
				 job.rd_ms / 1000, job.rd_ms / 100 % 10, job.opens,
				 (job.io_step ? job.io_step : job.read_step) >> 10, job.crc_ms / 1000, job.crc_ms / 100 % 10,
				 job.bit_ms / 1000, job.bit_ms / 100 % 10, job.bits);
			conn_log("EBACKUP", " -- ", n, (long)strlen(n));
		}
	}
	{
		/* for the rigs (NATFEATS=1 alone, guidelines 6.5): how it ended */
		char n[320];
		snprintf(n, sizeof(n), "EBACKUP job %s r=%d error=%d sent=%ld left=%ld new=%ld changed=%ld same=%ld deleted=%ld "
			 "bytes=%lu ms=%lu|%s\n", what == C_COMPARE ? "compare" : "backup", r, job.error, job.files_sent,
			 job.files_left_out, job.scan.count[SM_NEW], job.scan.count[SM_CHANGED], job.scan.count[SM_SAME],
			 job.scan.count[SM_DELETED], job.bytes_sent, pf_ms() - started, t);
		nf_debug(n);
	}
	if (r < 0)
		backup_alert(job_set, job.error, job.why);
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
			save_due = 1;	/* in turns of its own (an 8 MHz ST's last turn was 150 ms with it, 9 Dec 2026) */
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
	{
		char head[100], tail[40], sp[16];
		speed_str((unsigned long)done, pf_ms() - started, sp, sizeof(sp));
		snprintf(head, sizeof(head), " Restoring %s: %s", job_set->name,
			 rjob.i < rjob.n ? base_name(rjob.it[rjob.i].dest) : "");
		snprintf(tail, sizeof(tail), "  \xF9  %d%%%s%s", (pc * 100) >> 10, sp[0] ? "  \xF9  " : "", sp);
		head_tail(t, sizeof(t), head, tail);
	}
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
	/* the files restored, on their disks (EmuTOS holds a rename's directory sector: 12 Dec 2026) */
	if (rwhere[0])
		tos_flush(rwhere);
	else {
		short i;
		for (i = 0; i < job_set->nfolder; i++)
			tos_flush(job_set->folder[i]);
	}
	log_end(t, (unsigned long)rjob.bytes_done, pf_ms() - started);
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
	unsigned long t0;
	if (!running)
		return;
	if (acc_job) {
		acc_step();
		return;
	}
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
	if (status_owed) {
		status_owed = 0;
		progress();
		return;
	}
	t0 = pf_ms();
	r = bk_step(&job);
	if (r > 0) {
		/* the status line costs a Falcon 25-35 ms: after a step that took its slice it waits for a turn of
		   its own (the corpus's first backups had turns of 55 ms, 10 Dec 2026) */
		if (pf_ms() - t0 < eb_slice_ms)
			progress();
		else
			status_owed = 1;
		return;
	}
	finished(r);
}

void job_stop(void)
{
	if (acc_job) {
		/* EBackup quits: the accessory carries on, and writes LAST= itself */
		running = 0;
		acc_job = 0;
		return;
	}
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
	if (save_due && !running) {
		save_due = store_save_step();
		return 2;
	}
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
	/* the sets at their times while the program runs, looked at every 30 s: on plain TOS the accessory
	   stands aside meanwhile, and on a 1 MB machine there is none; where the system multitasks the
	   accessory keeps them (and its EB_STATE shows them here) */
	if (!running && pf_ms() - sched_at >= 30000UL && acc_find() < 0) {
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

