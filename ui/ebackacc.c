/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * ebackacc.c - EBACKUP.ACC, "E-Backup": the desk accessory that runs the
 * backup sets' schedule (daily at a time, every N hours, at start: sched.h)
 * and backs them up in the background (phase 2, decided 8 Dec 2026: option
 * B, as EMail and EMail check). EBACKUP.PRG does everything else.
 *
 * Built on EMail check's frame (EMail's ui/emailchk.c, the family's own:
 * guidelines 5.6), its rules the guidelines' 2.1 and 2.2:
 * - no accessory under 2 MB of ST RAM: its Desk entry says so, and the
 *   program backs up while open and at start there;
 * - its memory its own, taken once before the first event call (accmem.c):
 *   what it measured last (ACCMEMKB= in EBACKUP.INF) or what is set
 *   (ACCHEAPKB=); a backup that ran out of it asks for more next boot;
 * - the backup engine (src/: xfer.c, localgate.c) a step at a time, in
 *   slices between event calls, only while the mouse and keys rest
 *   (bgwork.c), and no file open across an event call (the engine's own);
 * - on plain TOS, while EBACKUP.PRG runs it stands aside (twin.c: the
 *   program answers TWIN_ASK through av_message): the program backs up, and
 *   writes each set's last backup (LAST=) the schedule counts from; once it
 *   has ended, EBACKUP.INF is read again;
 * - where the system multitasks (MagiC, MiNT with XaAES or N.AES) it backs up
 *   alongside everything, the program included: the program hands it Back
 *   up now and shows its backups (ebtwin.h: EB_RUN, EB_STATE, EB_STOP).
 * One EBACKUP.INF in the boot drive's root (6.1), read and written as the
 * program does (src/store.c).
 *
 * Opened from the Desk menu: the last backup and the next, the one running
 * with its share done, Back up now, Stop, Open EBackup (the design's window).
 * Started as a program, the same window once.
 */
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include "ui.h"
#include "tosflush.h"
#include "tos.h"
#include "alert.h"
#include "dialog.h"
#include "dlgbuild.h"
#include "aboutbox.h"
#include "aboutline.h"
#include "accmem.h"
#include "bgwork.h"
#include "twin.h"
#include "busy.h"
#include "av.h"
#include "notify.h"
#include "conn.h"
#include "http.h"
#include "util.h"
#include "icon.h"
#include "icon16.h"
#include "icon256.h"
#include "../src/plat.h"
#include "../src/sched.h"
#include "../src/localgate.h"
#include "ebtwin.h"
#include "ebwords.h"

short vdi_h, cw, ch, scr_w, scr_h, desk_x, desk_y, desk_w, desk_h, planes, gl_wchar, gl_hchar, ap_id;
extern short _is_acc;		/* crt0.S */
extern const char app_version[];

static short is_acc, menu_id = -1;
static char inf[20] = "C:\\ebackup.inf";
static long inf_size = -2;
static unsigned short inf_date, inf_time;	/* EBACKUP.INF as it was read */

/* the job: one set at a time */
static BACKUP job;
static short busy_job;			/* job is going */
static BSET *job_set;			/* (sets[]: only while it runs; the INF isn't read again meanwhile) */
static char job_name[32];
static char started[MAXSET];		/* "at start" sets done this boot (by sets[] slot; kept by name on a reread) */
static long tried[MAXSET];		/* a backup that failed: the schedule counts from it, not again at once */
static short prg_ran;			/* EBACKUP.PRG was seen busy_job */
static short reread = 1;		/* EBACKUP.INF to be looked at again */
static short asked = -1;		/* Back up now: the set (sets[] index) to do first, -1 none */
static short par;			/* the system multitasks: alongside the program (ebtwin.h) */
static short handed;			/* the job running was the program's Back up now: its alerts as the program's */
static short prg_ap = -1;		/* the program the job's EB_STATE goes to, -1 none */
static unsigned long state_at;		/* its last EB_STATE */
static short opened_once;		/* the user opened the window or asked: work may begin */
static unsigned long job_t0;		/* when the job began, for the log */

/* the last backup's words for the window, and a failure not yet shown */
static char last_line[80], last_detail[80];
static char told[160];			/* a failure, shown once at the next opening (or notified) */

/* ---------------- the log (Options > Write a log) ---------------- */

/* the lines of the log as the program writes them (EBACKUP.LOG, in the program's folder), the accessory's under its
   own name, so that what it does and why can be read there (17 Dec 2026) */
static short log_started, in_window;

static void alog(const char *fmt, ...)
{
	char t[240];
	va_list ap;
	if (!conn_logfile[0])
		return;
	va_start(ap, fmt);
	vsnprintf(t, sizeof(t), fmt, ap);
	va_end(ap);
	conn_log("EBACKACC", " -- ", t, (long)strlen(t));
}

#define FIRST_HEAP	(96L * 1024)
#define TT_FIRST	(512L * 1024)

/* ---------------- the few drawing calls the shared About box and
   dialogs take (gemui.h), as EMail check's: the system font ---------------- */

short text_pen = 1;

void clip_on(GRECT *r)
{
	short pxy[4];
	pxy[0] = r->x;
	pxy[1] = r->y;
	pxy[2] = r->x + r->w - 1;
	pxy[3] = r->y + r->h - 1;
	vs_clip(vdi_h, 1, pxy);
}

void clip_off(void)
{
	short pxy[4] = { 0, 0, 0, 0 };
	pxy[2] = scr_w - 1;
	pxy[3] = scr_h - 1;
	vs_clip(vdi_h, 0, pxy);
}

void fill(GRECT *r, short color)
{
	short pxy[4];
	if (r->w <= 0 || r->h <= 0)
		return;
	pxy[0] = r->x;
	pxy[1] = r->y;
	pxy[2] = r->x + r->w - 1;
	pxy[3] = r->y + r->h - 1;
	vsf_interior(vdi_h, 1);
	vsf_color(vdi_h, color);
	vsf_perimeter(vdi_h, 0);
	vswr_mode(vdi_h, 1);
	vr_recfl(vdi_h, pxy);
}

void line_col(short x1, short y1, short x2, short y2, short color)
{
	short p[4];
	p[0] = x1;
	p[1] = y1;
	p[2] = x2;
	p[3] = y2;
	vswr_mode(vdi_h, 1);
	vsl_color(vdi_h, color);
	v_pline(vdi_h, 2, p);
}

void hline(short x1, short x2, short y)
{
	line_col(x1, y, x2, y, 1);
}

void frame(GRECT *r, short color)
{
	short p[10];
	p[0] = p[6] = p[8] = r->x;
	p[1] = p[3] = p[9] = r->y;
	p[2] = p[4] = r->x + r->w - 1;
	p[5] = p[7] = r->y + r->h - 1;
	vswr_mode(vdi_h, 1);
	vsl_color(vdi_h, color);
	v_pline(vdi_h, 5, p);
}

void text_at(short x, short y, const char *s, long n, short cols, short flags)
{
	if (n > cols)
		n = cols;
	if (n > 120)
		n = 120;
	if (n <= 0)
		return;
	vswr_mode(vdi_h, 2);
	vst_color(vdi_h, (flags & TX_INVERSE) ? 0 : text_pen);
	vst_effects(vdi_h, 0);
	v_gtext_n(vdi_h, x, y, s, (short)n);
	if (flags & TX_BOLD)
		v_gtext_n(vdi_h, (short)(x + 1), y, s, (short)n);
}

void font_sys_push(void)
{
	vst_font(vdi_h, 1);
	vst_height(vdi_h, gl_hchar >= 16 ? 13 : 6, &cw, &ch);
	cw = gl_wchar;
	ch = gl_hchar;
}

void font_sys_pop(void)
{
}

/* the About box's icon goes to the screen from ST RAM: taken before the first event call (2.2) */
static unsigned short st_fallback[256];
static unsigned short *st_buf = st_fallback;

void *st_ram(long n)
{
	return n <= (long)sizeof(st_fallback) ? st_buf : 0;
}

/* ---------------- EBACKUP.INF ---------------- */

/* its memory keys, read before the heap is taken (2.1: nothing malloc'd before it): the start of the file,
   into a buffer of its own; [OPTIONS] comes first */
static void mem_keys(long *memkb, long *heapkb)
{
	static char buf[2048];
	char *k;
	long n;
	int h = pf_open(inf, PF_READ);
	*memkb = *heapkb = 0;
	if (h < 0)
		return;
	n = pf_read(h, buf, sizeof(buf) - 1);
	pf_close(h);
	buf[n > 0 ? n : 0] = 0;
	if ((k = strstr(buf, "\nACCMEMKB=")))
		*memkb = atol(k + 10);
	if ((k = strstr(buf, "\nACCHEAPKB=")))
		*heapkb = atol(k + 11);
	if ((k = strstr(buf, "\nNATFEATS=")) && k[10] == '1')
		nf_on = 1;
}

/* the program's (main.c): the machine's name, "This Atari's name" at first, and a size in words */
static const char *machine_name(void)
{
	long mch = get_cookie(0x5F4D4348L);	/* _MCH */
	if (get_cookie(0x5F43465FL))		/* _CF_ */
		return "FireBee";
	switch ((short)(mch >> 16)) {
	case 1: return "STE";
	case 2: return "TT";
	case 3: return "Falcon";
	}
	return "ST";
}

/* "980 bytes", "12 KB", "1.4 MB", "3.2 GB": unsigned, so a whole drive's 2 GB and more (its sign took it below 0,
   16 Dec 2026) */
void size_str(unsigned long n, char *out, int size)
{
	if (n < 1024)
		snprintf(out, size, "%lu bytes", n);
	else if (n < 1024UL * 1024)
		snprintf(out, size, "%lu KB", (n + 512) >> 10);
	else
		size_kb_str(n >> 10, out, size);
}

/* a size given in KB (a Gateway's thousands of MB): "12 KB", "1.4 MB", "3.2 GB" */
void size_kb_str(unsigned long kb, char *out, int size)
{
	unsigned long t;
	if (kb < 1024)
		snprintf(out, size, "%lu KB", kb);
	else if (kb < 1024UL * 1024) {
		t = kb * 10 / 1024;		/* tenths of a MB */
		snprintf(out, size, "%lu.%lu MB", t / 10, t % 10);
	} else {
		t = (kb >> 10) * 10 / 1024;	/* tenths of a GB */
		snprintf(out, size, "%lu.%lu GB", t / 10, t % 10);
	}
}

/* EBACKUP.INF's date and size against those it was read with: 1 changed (taken as read from now), 0 the same */
static int inf_changed(void)
{
	FSENT e;
	if (fs_stat(inf, &e) < 0)
		e.size = -1, e.date = e.time = 0;
	if (e.size == inf_size && e.date == inf_date && e.time == inf_time)
		return 0;
	inf_size = e.size;
	inf_date = e.date;
	inf_time = e.time;
	return 1;
}

/* Options > Write a log as EBACKUP.INF has it (LOG=): EBACKUP.LOG, in the program's folder (its path is in the INF),
   else next to the INF, the same file the program writes */
static void log_setup(void)
{
	char dir[200], *e;
	conn_log_size = pf_handle_size;
	if (!opt.log) {
		if (conn_logfile[0]) {
			alog("the log is off");
			conn_log_flush();
			conn_logfile[0] = 0;
		}
		return;
	}
	if (opt.folder[0])
		str_copy(dir, opt.folder, sizeof(dir));	/* EBackup's folder (FOLDER=), the program's: one log for both */
	else {
		str_copy(dir, opt.program[0] ? opt.program : inf, sizeof(dir));
		e = strrchr(dir, '\\');
		if (e)
			*e = 0;
		else
			dir[0] = 0;
	}
	path_join(conn_logfile, sizeof(conn_logfile), dir, "ebackup.log");
	if (!log_started) {
		char v[48];
		log_started = 1;
		snprintf(v, sizeof(v), "E-Backup %s (%s)", app_version, is_acc ? "accessory" : "program");
		conn_log_start(v);
		alog("%s; %s; the sets in %s; %d set%s; Gateway %s:%u; EBackup at %s", par ? "the system multitasks" : "plain TOS",
		     fs_keep_open ? "MiNT" : "no MiNT", inf, nsets, nsets == 1 ? "" : "s", opt.gate[0] ? opt.gate : "not set",
		     opt.gateport, opt.program[0] ? opt.program : "unknown");
	}
}

/* the sets read again when the file changed (the program wrote it); never while a job runs on one of them */
static void settings(void)
{
	char done[MAXSET][32];
	short i, j;
	if (busy_job || !inf_changed())
		return;
	for (i = 0; i < nsets; i++)
		str_copy(done[i], started[i] ? sets[i]->name : "", sizeof(done[i]));
	j = nsets;
	store_init(inf, machine_name());
	/* "at start" done this boot, kept by the set's name (and failures forgotten: the sets may have changed) */
	memset(started, 0, sizeof(started));
	memset(tried, 0, sizeof(tried));
	for (i = 0; i < nsets; i++) {
		short k;
		for (k = 0; k < j; k++)
			if (done[k][0] && !strcmp(done[k], sets[i]->name))
				started[i] = 1;
	}
	nf_on = nf_on || opt.natfeats;
	/* under MiNT the accessory is a process of its own, and its files stay its own between events; on a
	   single-tasking TOS they belong to whichever program runs, so each read opens and closes its file */
	fs_keep_open = get_cookie(0x4D694E54L) != 0;	/* MiNT */
	pf_flush = tos_flush;	/* EBACKUP.INF's rename on its disk at once, under EmuTOS too (futil's hook) */
	log_setup();
	alog("EBACKUP.INF read: %d set%s", nsets, nsets == 1 ? "" : "s");
}

/* its memory ran out: more next boot (the guidelines, 2.1), said once */
static short mem_told;

static void mem_short(void)
{
	if (!is_acc || mem_told)
		return;
	mem_told = 1;
	opt.accmemkb = (short)acc_mem_full_kb();
	alog("the accessory's memory ran out: %d KB asked for at the next boot", opt.accmemkb);
	store_save();
	inf_changed();
}

static void mem_note(void)
{
	long kb;
	if (!is_acc || !acc_heap_bytes || mem_told)
		return;
	kb = acc_mem_kb(16L * 1024, 16L * 1024);
	if (!acc_mem_moved(kb, opt.accmemkb))
		return;
	opt.accmemkb = (short)kb;
	store_save();
	inf_changed();
}

/* ---------------- the schedule ---------------- */

static long now_min(void)
{
	PFTIME t;
	pf_now(&t);
	return sched_minutes(&t);
}

/* the set to back up now: one asked for, else the first due; -1 none */
static short due_set(void)
{
	long now = now_min();
	short i;
	if (asked >= 0 && asked < nsets)
		return asked;
	for (i = 0; i < nsets; i++) {
		BSET s = *sets[i];
		if (tried[i] > s.last)
			s.last = tried[i];	/* failed: due again at its next time (the design's) */
		if (sched_due(&s, now, started[i]))
			return i;
	}
	return -1;
}

/* "today 18:00", "tomorrow 09:00", else "12.12.26 18:00" */
static void when_words(long m, char *out, int size)
{
	PFTIME t;
	long today = now_min();
	long day = m / 1440L, td = today / 1440L;
	sched_time(m, &t);
	if (day == td)
		snprintf(out, size, "today %02d:%02d", t.hour, t.min);
	else if (day == td + 1)
		snprintf(out, size, "tomorrow %02d:%02d", t.hour, t.min);
	else
		snprintf(out, size, "%02d.%02d.%02d %02d:%02d", t.day, t.mon, t.year % 100, t.hour, t.min);
}

/* the set due next and when: the window's "Next:" (-1 none) */
static short next_set(long *when)
{
	long now = now_min(), best = 0;
	short i, k = -1;
	for (i = 0; i < nsets; i++) {
		long n = sched_next(sets[i], now, started[i]);
		if (n && (!best || n < best)) {
			best = n;
			k = i;
		}
	}
	*when = best;
	return k;
}

/* ---------------- a backup ---------------- */

static const char *xe_words(const BSET *s, int error)
{
	/* the program's words for each (decided 8 and 9 Dec 2026) */
	static char t[80];
	switch (error) {
	case XE_GATE:
		if (s && s->dest[0])
			snprintf(t, sizeof(t), "%.40s can't be reached", s->dest);
		else
			str_copy(t, "the Gateway doesn't answer", sizeof(t));
		return t;
	case XE_FULL:
		return s && s->dest[0] ? "its disk is full" : "the Gateway's disk is full";
	case XE_MEMORY:
		return "not enough memory";
	case XE_STOPPED:
		return "stopped";
	}
	return "refused";
}

/* a set's backup begun: 0, else the XE_ error it couldn't begin with */
static int begin(short k)
{
	static const char *roots[MAXFOLDER];
	static char skip[FOLDERLEN];
	SCANSET walk;
	unsigned short port;
	const char *base;
	BSET *s = sets[k];
	short i;
	int fast = get_cookie(0x5F435055L) >= 20;
	asked = -1;
	for (i = 0; i < s->nfolder; i++)
		roots[i] = s->folder[i];
	walk.roots = roots;
	walk.nroots = s->nfolder;
	walk.leaveout = s->leaveout;
	walk.datesize = opt.datesize;
	str_copy(skip, s->dest, sizeof(skip));
	if (strlen(skip) > 3 && skip[strlen(skip) - 1] == '\\')
		skip[strlen(skip) - 1] = 0;
	walk.skip = skip[0] ? skip : 0;
	base = set_base(s, &port);
	if (!s->dest[0] && !opt.gate[0]) {
		started[k] = 1;		/* nowhere to back it up: at its next time, not at once */
		tried[k] = now_min();
		alog("can't begin %s: no Gateway address is set", s->name);
		return XE_GATE;
	}
	if (bk_begin(&job, base, port, opt.atari, s->name, &walk, opt.keep, opt.clearbit, 8192L)) {
		bk_free(&job);
		mem_short();
		started[k] = 1;
		tried[k] = now_min();
		alog("can't begin %s: not enough memory for its list of files", s->name);
		return XE_MEMORY;
	}
	job.read_step = fast ? 4096L : 2048L;
	eb_slice_ms = fast ? 20 : 40;
	busy_job = 1;
	job_set = s;
	str_copy(job_name, s->name, sizeof(job_name));
	{
		char t[80];
		snprintf(t, sizeof(t), "EBACKUPACC begins %s%s", s->name, handed ? " (asked by EBackup)" : "");
		pf_debug(t);
	}
	alog("begins %s, to %s%s", s->name, set_where(s), handed ? " (asked by EBackup)" : in_window ? " (asked in the window)" : "");
	state_at = 0;
	job_t0 = pf_ms();
	return 0;
}

/* ---------------- the program alongside (ebtwin.h) ---------------- */

/* the program twin.c found, where the system multitasks: -1 none */
static short prg_id(void)
{
	return par ? twin_prg() : -1;
}

static void post_state(short k, short st, short a, short b, short c, short d)
{
	short m[8];
	if (prg_ap < 0 || prg_ap != prg_id())
		return;
	m[0] = EB_STATE;
	m[1] = ap_id;
	m[2] = 0;
	m[3] = (short)((k << 8) | st);
	m[4] = a;
	m[5] = b;
	m[6] = c;
	m[7] = d;
	appl_write(prg_ap, 16, m);
}

static short job_place(void)
{
	short k;
	for (k = 0; k < nsets && sets[k] != job_set; k++)
		;
	return k;
}

/* the job running, every second, to the program where it runs alongside (it shows the job) */
static void tell_running(void)
{
	unsigned long now = pf_ms();
	long all, done, pm;
	if (!busy_job || (state_at && now - state_at < EB_STATE_MS))
		return;
	state_at = now;
	if (prg_ap < 0 && (prg_ap = prg_id()) < 0)
		return;
	all = (long)job.scan.send_bytes;
	done = (long)(job.bytes_sent + job.bytes_safe);	/* (a backup cut short's files safe already: done) */
	pm = job.state < XS_SEND || all <= 0 ? 0 : done / (all / 1000 + 1);
	post_state(job_place(), EBS_RUN, (short)(pm > 1000 ? 1000 : pm), 0, 0, 0);
}

/* the job's end, to the program: the set's place in the list as it was, its files and KB */
static void tell_end(short k, short st, int error)
{
	unsigned long kb = (unsigned long)job.bytes_sent >> 10;
	if (prg_ap < 0 && (prg_ap = prg_id()) < 0)
		return;
	if (st == EBS_FAILED)
		post_state(k, st, (short)error, 0, (short)(kb >> 16), (short)kb);
	else
		post_state(k, st, (short)((unsigned long)job.files_sent >> 16), (short)job.files_sent, (short)(kb >> 16),
			   (short)kb);
}

/* the program's EB_RUN and EB_STOP (only from the program twin.c found): 1 taken */
static int prg_message(const short *msg)
{
	short k;
	int e;
	if (msg[0] != EB_RUN && msg[0] != EB_STOP)
		return 0;
	if (msg[1] != prg_id())
		return 1;
	prg_ap = msg[1];
	if (msg[0] == EB_STOP) {
		alog("EBackup asked to stop%s", busy_job ? "" : " (nothing is running)");
		if (busy_job)
			conn_stop = 1;
		return 1;
	}
	opened_once = 1;
	if (busy_job)
		alog("EBackup asked for the set %d, but %s is running: its state sent", (int)msg[3], job_name);
	else
		alog("EBackup asked for the set %d", (int)msg[3]);
	if (busy_job) {
		state_at = 0;		/* busy with another: its EB_STATE at once, the program shows that one */
		tell_running();
		return 1;
	}
	settings();			/* the sets as the program saved them */
	k = msg[3];
	if (k < 0 || k >= nsets) {
		post_state(k < 0 ? 0 : k, EBS_FAILED, XE_REFUSED, 0, 0, 0);
		return 1;
	}
	handed = 1;
	if ((e = begin(k)) != 0) {
		post_state(k, EBS_FAILED, (short)e, 0, 0, 0);
		backup_alert(sets[k], e, "");
		handed = 0;
		return 1;
	}
	tell_running();
	return 1;
}

static void finished(int r)
{
	char sz[24];
	long now = now_min();
	short k, was_handed = handed;
	busy_job = 0;
	handed = 0;
	k = job_place();
	tell_end(k, r == 0 ? EBS_DONE : job.error == XE_STOPPED ? EBS_STOPPED : EBS_FAILED, job.error);
	if (k < nsets) {
		started[k] = 1;
		tried[k] = r == 0 ? 0 : now;
	}
	if (r == 0) {
		/* EBACKUP.INF as it is now (the program may have saved it meanwhile), then LAST= */
		settings();
		for (k = 0; k < nsets && strcmp(sets[k]->name, job_name); k++)
			;
		if (k < nsets) {
			sets[k]->last = now;
			started[k] = 1;
			tried[k] = 0;
		}
		size_str((long)job.bytes_sent, sz, sizeof(sz));
		snprintf(last_line, sizeof(last_line), "Last: %s, today %02d:%02d", job_name, (int)(now % 1440L / 60),
			 (int)(now % 60L));
		snprintf(last_detail, sizeof(last_detail), "  %ld file%s, %s, all safe", job.files_sent,
			 job.files_sent == 1 ? "" : "s", sz);
		store_save();		/* LAST=: the program counts from it too */
		inf_changed();
		mem_note();
	} else {
		snprintf(last_line, sizeof(last_line), "Last: %s, not done:", job_name);
		snprintf(last_detail, sizeof(last_detail), "  %s", xe_words(job_set, job.error));
		if (job.error == XE_MEMORY)
			mem_short();
		if (was_handed || (in_window && job.error != XE_STOPPED))
			backup_alert(job_set, job.error, job.why);	/* asked for from EBackup or in the window: its alerts */
		else if (job.error != XE_STOPPED) {
			/* shown once: a notification where there is one (MiNT with XaAES or N.AES), else at the
			   next opening (the design's) */
			snprintf(told, sizeof(told), "The backup of %s|wasn't done: %s.", job_name, xe_words(job_set, job.error));
			if (notify_send("E-Backup", told, 0, 1))
				told[0] = 0;
		}
	}
	{
		char t[200];
		snprintf(t, sizeof(t), "EBACKUPACC job %s r=%d error=%d sent=%ld bytes=%lu|%s %s", job_name, r, job.error,
			 job.files_sent, job.bytes_sent, last_line, last_detail);
		pf_debug(t);
	}
	if (conn_logfile[0]) {
		/* the end as the program writes it: its words, how long and how fast; then where the time went */
		char sp[16], t[200];
		unsigned long ms = pf_ms() - job_t0;
		speed_str(job.bytes_sent, ms, sp, sizeof(sp));
		if (r == 0)
			size_str(job.bytes_sent, sz, sizeof(sz)), snprintf(t, sizeof(t), "Backed up %s: %ld file%s, %s", job_name,
				 job.files_sent, job.files_sent == 1 ? "" : "s", sz);
		else if (job.error == XE_STOPPED)
			snprintf(t, sizeof(t), "Backup of %s stopped; what was sent is kept", job_name);
		else
			snprintf(t, sizeof(t), "Backup of %s not done: %s%s%.60s", job_name, xe_words(job_set, job.error),
				 job.why[0] ? ": " : "", job.why);
		alog("%s in %lu:%02lu%s%s%s", t, ms / 60000UL, ms / 1000UL % 60, sp[0] ? " (" : "", sp, sp[0] ? ")" : "");
		log_job_times("EBACKACC", &job);
	}
	if (job_set && job_set->dest[0])
		tos_flush(job_set->dest);	/* the store's last renames on its disk (EmuTOS holds them: 12 Dec 2026) */
	bk_free(&job);
	job_set = 0;
	conn_stop = 0;
	prg_ap = -1;
}

/* a slice of the job; 0 when it ended */
static int step(void)
{
	int r = bk_step(&job);
	if (r > 0)
		return 1;
	finished(r);
	return 0;
}

/* ---------------- the window ---------------- */

/* starting EBACKUP.PRG, as EMail check starts EMail: only where something can (an AES that runs programs side
   by side, or an AV desktop); elsewhere the window says to start it */
#define AV_STARTPROG	0x4722

static short av_desktop(void)
{
	static const char *const names[] = { "THING   ", "TERADESK", "GEMINI  ", "JINNEE  " };
	short i, id;
	for (i = 0; i < (short)(sizeof(names) / sizeof(names[0])); i++)
		if ((id = appl_find(names[i])) >= 0 && id != ap_id)
			return id;
	return -1;
}

static void start_program(void)
{
	static char prg[160], tail[2];
	short desk = eb_parallel() ? -1 : av_desktop();
	char *e;
	if (opt.program[0])
		str_copy(prg, opt.program, sizeof(prg));
	else if (opt.folder[0])
		path_join(prg, sizeof(prg), opt.folder, "EBACKUP.PRG");
	else
		prg[0] = 0;
	if (!pf_exists(prg)) {
		alog("Open EBackup: %s isn't there", prg[0] ? prg : "the program's place isn't known");
		alert(1, "[1][EBACKUP.PRG isn't where it|was. Start it once from|where it is now.][ OK ]");
		return;
	}
	if (prg[1] == ':' && (e = strrchr(prg, '\\'))) {
		*e = 0;
		Dsetdrv((prg[0] & ~0x20) - 'A');
		Dsetpath(prg[2] ? prg + 2 : "\\");
		*e = '\\';
	}
	if (desk >= 0) {
		short m[8];
		m[0] = AV_STARTPROG;
		m[1] = ap_id;
		m[2] = 0;
		m[3] = (short)((unsigned long)prg >> 16);
		m[4] = (short)(unsigned long)prg;
		m[5] = (short)((unsigned long)tail >> 16);
		m[6] = (short)(unsigned long)tail;
		m[7] = 0;
		appl_write(desk, 16, m);
		alog("Open EBackup: %s asked of the desktop (AV_STARTPROG)", prg);
	} else if (!shel_write(1, 1, 1, prg, tail)) {
		alog("Open EBackup: %s: shel_write refused it", prg);
		alert(1, "[1][Couldn't start EBackup.][ OK ]");
		return;
	} else
		alog("Open EBackup: %s started with shel_write", prg);
	pf_debug("EBACKUPACC starts EBackup");
}

/* Open EBackup, always there: the program's window brought to the front where it runs already, else the program
   started (the user asked for it never to be greyed, 17 Dec 2026) */
static void open_ebackup(void)
{
	if (twin_prg() >= 0 && twin_pass("")) {
		alog("Open EBackup: EBACKUP.PRG is running: its window to the front");
		return;
	}
	start_program();
}

#define AW 42			/* the window's width, characters */
#define NOWW (AW - 4)		/* the Now line and its bar: as wide as the window's text */

/* the window as the loop keeps it: its objects, and the share shown now */
static struct {
	OBJECT *t;
	short line, bg, bar;		/* the Now line, the bar's ground and its filled part (-1: none while nothing runs) */
	short pc, w;			/* the share and the bar's width shown */
	unsigned long at;		/* when they were looked at last */
} wn;
static char l_now[NOWW + 2];

/* "Now: Docs... 42%", filled to the window's width: the text is changed in place, so the object keeps its size */
static void now_text(int pc)
{
	char nm[28];
	short n;
	str_copy(nm, job_name, 25);
	n = (short)snprintf(l_now, sizeof(l_now), "Now: %s... %d%%", nm, pc > 100 ? 100 : pc);
	while (n < NOWW)
		l_now[n++] = ' ';
	l_now[NOWW] = 0;
}

static int job_share(void)
{
	long all = (long)job.scan.send_bytes, done = (long)(job.bytes_sent + job.bytes_safe);
	return job.state < XS_SEND || all <= 0 ? 0 : (int)(done / (all / 100 + 1));
}

/* what a running backup has done, to the window: the Now line and the bar, drawn where they changed */
static void window_progress(void)
{
	int pc = job_share();
	short w;
	if (wn.line < 0)
		return;
	if (pc > 100)
		pc = 100;
	if (pc == wn.pc && pf_ms() - wn.at < 1000)
		return;
	wn.at = pf_ms();
	if (pc != wn.pc) {
		wn.pc = (short)pc;
		now_text(pc);
		dlg_draw_range(wn.t, wn.line, wn.line, (short)(wn.line + 1), 1, 0);
	}
	w = (short)(job.state < XS_SEND || job.scan.send_bytes <= 0 ? 0 : (long)NOWW * pc / 100);
	if (w != wn.w) {
		wn.w = w;
		if (w > 0) {
			wn.t[wn.bar].ob_width = (short)(w * cw);
			wn.t[wn.bar].ob_flags &= ~HIDETREE;
		}
		dlg_draw_range(wn.t, wn.bg, wn.bg, (short)(wn.bar + 1), 1, 0);
	}
}

#define WR_CLOSE   0
#define WR_REBUILD 1		/* a backup began or ended: the window is laid out again */
#define WR_OPEN    2		/* Open EBackup */

/* one showing of the design's window: the last backup and the next, the one running with its bar, and its buttons.
   It stays while a backup runs (the user asked for it, 17 Dec 2026): the work goes on in its own loop, a step between
   looks at the mouse and keys, and the window is laid out again when a backup begins or ends */
static int window_once(void)
{
	DLGB b;
	OBJECT *t;
	static char l_next[80], l_last[80], l_detail[80];
	short o_now, o_stop, o_open, o_ok, o_bar = -1, o_bg = -1, o_line = -1, k, x, y, w, h, next = 0, res = WR_CLOSE, drawn = 0;
	long when;
	str_copy(l_last, last_line[0] ? last_line : "Last: none since the Atari started", sizeof(l_last));
	str_copy(l_detail, last_detail, sizeof(l_detail));
	k = next_set(&when);
	if (k >= 0) {
		char wd[24];
		when_words(when, wd, sizeof(wd));
		snprintf(l_next, sizeof(l_next), "Next: %s, %s", sets[k]->name, wd);
	} else
		str_copy(l_next, "Next: none: every set is by hand", sizeof(l_next));
	if (!db_alloc(&b, 16, 4, 0, 0, 0))
		return WR_CLOSE;
	{
		/* the Now line and its bar only while a backup runs: the buttons under the last line shown */
		short by = busy_job ? 9 : 6;
		db_begin(&b, AW, (short)(by + 2));
		db_band(&b, AW, " E-Backup");
		db_text(&b, 2, 2, l_last);
		db_text(&b, 2, 3, l_detail);
		db_text(&b, 2, 4, l_next);
		if (busy_job) {
			short bw = (short)(job.state < XS_SEND || job.scan.send_bytes <= 0 ? 0 : (long)NOWW * job_share() / 100);
			if (bw > NOWW)
				bw = NOWW;
			now_text(job_share());
			o_line = db_text(&b, 2, 6, l_now);
			o_bg = db_add(&b, G_BOX, 0, 0, 0x00011100L, 2, 7, NOWW, 1);
			o_bar = db_add(&b, G_BOX, 0, 0, 0x00011171L, 2, 7, bw > 0 ? bw : 1, 1);
			wn.w = bw;
			if (bw <= 0)
				b.tree[o_bar].ob_flags |= HIDETREE;
		}
		o_now = db_button(&b, 2, by, 13, "Back up now", SELECTABLE | EXIT);
		o_stop = db_button(&b, 16, by, 6, "Stop", SELECTABLE | EXIT);
		o_open = db_button(&b, 23, by, 12, "Open EBackup", SELECTABLE | EXIT);
		o_ok = db_button(&b, AW - 6, by, 4, "OK", SELECTABLE | EXIT | DEFAULT);
	}
	db_end(&b);
	t = b.tree;
	if (busy_job)
		t[o_now].ob_state |= DISABLED;
	else
		t[o_stop].ob_state |= DISABLED;
	wn.t = t;
	wn.line = o_line;
	wn.bg = o_bg;
	wn.bar = o_bar;
	wn.pc = (short)(busy_job ? (job_share() > 100 ? 100 : job_share()) : -1);
	wn.at = pf_ms();
	dlg_name("E-Backup");
	dlg_open(t, &x, &y, &w, &h);
	in_window = 1;
	for (;;) {
		AEVENT e;
		short m[8], which, cont = 1, kr;
		/* a running backup goes on between the looks at the mouse and keys (none on plain TOS while EBackup runs:
		   the program has it); none running, the window waits for the user */
		int work = busy_job && (par || twin_prg() < 0);
		which = dlg_evnt(MU_KEYBD | MU_BUTTON | (work ? MU_TIMER : 0), DLG_CLICKS, 1, 1, 0, m, &e);
		if (which & MU_KEYBD) {
			if (dlg_cancel_key(e.kreturn, 0)) {
				next = o_ok;	/* Esc and Undo: as OK */
				break;
			}
			cont = form_keybd(t, 0, 0, e.kreturn, &next, &kr);
			if (!cont)
				break;
		}
		if (which & MU_BUTTON) {
			next = dlg_find(t, e.mx, e.my);
			if (next < 0) {
				Bconout(2, 7);	/* outside the box: the bell, as form_do */
				continue;
			}
			cont = form_button(t, next, e.breturn, &next);
#ifdef DLG_CLICK
			if (!cont)
				dlg_touch(t, &next, e.mx, e.my);
#endif
			if (!cont)
				break;
		}
		if (work && !(which & (MU_KEYBD | MU_BUTTON)) && drawn) {
			/* the Now line and the bar: a turn of their own, so a step and a drawing don't add up */
			window_progress();
			drawn = 0;
		} else if (work && !(which & (MU_KEYBD | MU_BUTTON))) {
			if (!step()) {
				res = WR_REBUILD;	/* it ended: the Now line and its bar go, the buttons as they were */
				next = 0;
				evnt_timer_(1);		/* the window closes in the turn after the last step's */
				break;
			}
			drawn = 1;
		}
	}
	in_window = 0;
	if (next > 0 && res != WR_REBUILD) {
		next &= 0x7fff;
		t[next].ob_state &= ~SELECTED;
		if (next == o_stop) {
			if (busy_job) {
				alog("window: Stop");
				conn_stop = 1;		/* the backup ends in the next steps: this window stays */
			}
			res = WR_REBUILD;
		} else if (next == o_now && !busy_job) {
			/* the set due next, or the first set: now, with the window open */
			short set = k >= 0 ? k : 0;
			opened_once = 1;
			bg_opened();
			alog("window: Back up now: %s", sets[set]->name);
			if (!par && twin_prg() >= 0) {
				/* plain TOS with EBackup running: the program has the machine; this one waits for it */
				asked = set;
				alog("EBACKUP.PRG is running: the backup waits for it");
				res = WR_CLOSE;
			} else {
				int e2;
				in_window = 1;
				e2 = begin(set);
				in_window = 0;
				if (e2)
					backup_alert(sets[set], e2, "");
				res = WR_REBUILD;
			}
		} else if (next == o_open) {
			res = WR_OPEN;
		}
	}
	dlg_close();
	db_free(&b);
	wn.t = 0;
	return res;
}

/* EBackup's folder is there: FOLDER= in EBACKUP.INF names a folder that exists (a bare drive's root always does) */
static int folder_there(const char *p)
{
	FSENT e;
	if (!p[0])
		return 0;
	if (p[1] == ':' && p[2] == '\\' && !p[3])
		return 1;
	return fs_stat(p, &e) >= 0;
}

/* No folder known, or the one in the INF gone: ask where it is (guidelines 6.1, as ECal's and EContact's
   locate_folder; the words decided 19 Dec 2026). The accessory never guesses and writes nothing before the
   answer. 1: the folder is known and saved; 0: Cancel, no window opens */
static int locate_folder(void)
{
	char use[8 + 8], path[200], name[20], *e;
	short b, button = 0, drv = (short)('A' + boot_drive());
	snprintf(use, sizeof(use), "%c:\\EBACKUP", drv);
	if (!opt.folder[0])
		b = alert(1, "[2][Where is EBackup's folder,|with EBACKUP.PRG and its log?|Or use %s?][Locate...|Use %c:|Cancel]", use,
			  drv);
	else
		b = alert(1, "[2][EBackup's folder is not at|%s.|Show me where it is, or use|%s?][Locate...|Use %c:|Cancel]",
			  opt.folder, use, drv);
	if (b == 3) {
		alog("EBackup's folder asked for: Cancel");
		return 0;
	}
	if (b == 2) {
		str_copy(path, use, sizeof(path));
		if (!folder_there(path))
			fs_mkdir(path);		/* the answer was to use it: it is made, so the log has a place */
	} else {
		snprintf(path, sizeof(path), "%c:\\*.*", drv);
		name[0] = 0;
		fsel_exinput(path, name, &button, "EBackup's folder: pick any file in it");
		if (!button || !name[0]) {
			alog("EBackup's folder asked for: Locate...: no file chosen");
			return 0;
		}
		e = strrchr(path, '\\');
		if (e)
			*e = 0;
		if (path[1] == ':' && !path[2]) {	/* a bare root keeps its backslash */
			path[2] = '\\';
			path[3] = 0;
		}
	}
	str_copy(opt.folder, path, sizeof(opt.folder));
	store_save();
	inf_changed();
	log_setup();
	alog("EBackup's folder: %s (%s)", opt.folder, b == 2 ? "the default" : "chosen");
	return 1;
}

/* the window: shown again when a backup began or ended, until OK; Open EBackup after it is closed */
static void opened(void)
{
	int r;
	opened_once = 1;
	bg_opened();
	settings();
	if (!folder_there(opt.folder) && !locate_folder()) {
		alog("the window isn't opened: EBackup's folder isn't known");
		return;
	}
	pf_debug("EBACKUPACC opened");
	if (told[0]) {
		alert(1, "[3][%s][ OK ]", told);
		told[0] = 0;
	}
	if (!nsets) {
		alert(1, "[1][E-Backup has no sets yet:|make one in EBackup.][ OK ]");
		alog("the window opened: no sets yet");
		return;
	}
	alog("the window opened%s", busy_job ? " (a backup is running)" : "");
	for (;;) {
		r = window_once();
		if (r != WR_REBUILD)
			break;
		/* the window closed in this turn, laid out and drawn again in the next: neither stretch is long
		   (the guidelines' Speed: a key, then a background slice) */
		evnt_timer_(1);
	}
	alog("the window closed%s", r == WR_OPEN ? ": Open EBackup" : "");
	if (r == WR_OPEN)
		open_ebackup();
}

/* ---------------- start ---------------- */

static int vwk_open(void)
{
	short work_out[57], d;
	vdi_h = graf_handle(&gl_wchar, &gl_hchar, &d, &d);
	vdi_h = v_opnvwk_(vdi_h, work_out);
	if (vdi_h <= 0)
		return 0;
	scr_w = work_out[0] + 1;
	scr_h = work_out[1] + 1;
	vq_extnd(vdi_h, 1, work_out);
	planes = work_out[4];
	cw = gl_wchar;
	ch = gl_hchar;
	vst_alignment(vdi_h, 0, 5);
	return 1;
}

static void acc_memory(long memkb, long heapkb)
{
	acc_heap_take(FIRST_HEAP, TT_FIRST, heapkb, memkb);
	{
		void *p = acc_core(sizeof(st_fallback), 0);	/* ST RAM, for the icon: its own on plain TOS (2.2) */
		if ((long)p > 0)
			st_buf = p;
	}
}

/* common/atari/cpucheck.c runs first and calls app_main: on the other machine the accessory keeps its Desk
   entry and says which package to install (the guidelines, 7.4 and 2.2) */
const long cpu_need = 0;
const char cpu_acc_name[] = "  E-Backup";	/* the Desk entry (decided 8 Dec 2026) */
#ifdef __mcoldfire__
const char cpu_alert[] = "[3][EBACKUP.ACC is for the|FireBee. On an ST, a TT or a|Falcon, install EBackup's|standard package.][ Quit ]";
const char cpu_acc_alert[] = "[3][EBACKUP.ACC is for the|FireBee. On an ST, a TT or a|Falcon, install EBackup's|standard package.][ OK ]";
#else
const char cpu_alert[] = "";
const char cpu_cf_alert[] = "[3][EBACKUP.ACC is for the ST,|TT and Falcon. On the FireBee,|install EBackup's FireBee|package.][ Quit ]";
const char cpu_cf_acc_alert[] = "[3][EBACKUP.ACC is for the ST,|TT and Falcon. On the FireBee,|install EBackup's FireBee|package.][ OK ]";
#endif

/* work may run now: as bgwork says on plain TOS; where the system multitasks once the minute after the start
   has passed (or the user asked), whatever the program in front does */
static int may_work(void)
{
	if (!par)
		return bg_may_work();
	return opened_once || pf_ms() >= (unsigned long)BG_QUIET * 1000UL;
}

int app_main(void)
{
	short msg[8];
	AEVENT ev;
	long memkb, heapkb;
	is_acc = _is_acc;
	ap_id = appl_init();
	if (ap_id < 0)
		return 1;
	if (is_acc)
		menu_id = menu_register(ap_id, "  E-Backup");
	if (is_acc && acc_small_machine()) {
		/* under 2 MB of ST RAM no family accessory runs (guidelines 2.1): the program backs up while open
		   and at start there */
		for (;;) {
			evnt_multi_(MU_MESAG, 0, 0, 0, 0, msg, &ev);
			if (msg[0] == AC_OPEN && msg[4] == menu_id)
				acc_small_alert("E-Backup", "EBACKUP.ACC");
		}
	}
	inf[0] = (char)('A' + boot_drive());
	mem_keys(&memkb, &heapkb);
	vwk_open();
	wind_get(0, WF_WORKXYWH, &desk_x, &desk_y, &desk_w, &desk_h);
	twin_init("EBACKUP");
	av_init("EBACKACC");
	notify_init("EBACKACC");	/* before the first event call: its memory */
	notify_ask();
	net_init();
	pf_idle = busy_idle;
	dlg_title = "E-Backup";
	conn_bufsize = 4096;
	snprintf(http_user_agent, sizeof(http_user_agent), "EBackup/%s (Atari)", app_version);
	if (!is_acc) {
		settings();
		opened();
		v_clsvwk(vdi_h);
		appl_exit();
		return 0;
	}
	acc_memory(memkb, heapkb);
	bg_init(BG_QUIET);
	par = (short)eb_parallel();

	for (;;) {
		short which, pending, prg;
		pending = (short)(busy_job || reread || due_set() >= 0);
		which = evnt_multi_(MU_MESAG | MU_TIMER, 0, 0, 0,
				    par && pending && may_work() ? BG_PACE : bg_timer(pending, 30000), msg, &ev);
		bg_tick();
		if ((which & MU_MESAG) && (notify_message(msg) || prg_message(msg)))
			which &= ~MU_MESAG;
		if (which & MU_MESAG) {
			const char *va;
			switch (msg[0]) {
			case AC_OPEN:
				if (msg[4] == menu_id) {
					alog("AC_OPEN: the Desk menu");
					opened();
				}
				break;
			case AC_CLOSE:
				alog("AC_CLOSE: the program in front changed");
				twin_reset();
				break;
			default:
				if (av_message(msg, &va) == AV_START) {
					alog("VA_START: the window asked for");
					opened();
				}
				break;
			}
		}
		/* on plain TOS EBackup backs up while it runs; once it has ended, its sets and their LAST= are read
		   again. Where the system multitasks the two run alongside: the program hands its backups here */
		prg = !par && twin_prg() >= 0;
		if (prg) {
			if (!prg_ran)
				alog("EBACKUP.PRG is running (plain TOS): the accessory stands aside");
			prg_ran = 1;
		} else if (prg_ran) {
			prg_ran = 0;
			reread = 1;
			alog("EBACKUP.PRG has ended: EBACKUP.INF is read again");
		}
		tell_running();
		if (prg)
			continue;
		{
			/* why work waits, said when it changes (and not more than once in 10 s) */
			static short was = -1;
			static unsigned long was_at;
			short may = (short)may_work();
			if (pending && may != was && pf_ms() - was_at >= 10000UL) {
				was = may;
				was_at = pf_ms();
				if (may)
					alog("work may begin");
				else
					alog("work waits: %s", par ? "the quiet minute after the start" :
					     "the quiet minute after the start, or the mouse and keys are in use");
			} else if (!pending)
				was = -1;
		}
		if (!may_work())
			continue;
		bg_begin();
		if (reread) {
			reread = 0;
			settings();		/* the file read, a turn of its own */
			continue;
		}
		if (!busy_job) {
			short k = due_set();
			if (k < 0)
				continue;
			alog("%s is due", sets[k]->name);
			begin(k);
			continue;		/* the start a turn of its own */
		}
		while (step() && bg_more())
			;
	}
}
