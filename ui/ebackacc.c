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

/* the last backup's words for the window, and a failure not yet shown */
static char last_line[80], last_detail[80];
static char told[160];			/* a failure, shown once at the next opening (or notified) */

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
}

/* its memory ran out: more next boot (the guidelines, 2.1), said once */
static short mem_told;

static void mem_short(void)
{
	if (!is_acc || mem_told)
		return;
	mem_told = 1;
	opt.accmemkb = (short)acc_mem_full_kb();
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
		return XE_GATE;
	}
	if (bk_begin(&job, base, port, opt.atari, s->name, &walk, opt.keep, opt.clearbit, 8192L)) {
		bk_free(&job);
		mem_short();
		started[k] = 1;
		tried[k] = now_min();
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
	state_at = 0;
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
		if (busy_job)
			conn_stop = 1;
		return 1;
	}
	opened_once = 1;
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
		if (was_handed)
			backup_alert(job_set, job.error, job.why);	/* asked for from EBackup: its alerts */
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

static int can_start(void)
{
	return opt.program[0] && (eb_parallel() || av_desktop() >= 0);
}

static void start_program(void)
{
	static char prg[160], tail[2];
	short desk = eb_parallel() ? -1 : av_desktop();
	char *e;
	str_copy(prg, opt.program, sizeof(prg));
	if (!pf_exists(prg)) {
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
	} else if (!shel_write(1, 1, 1, prg, tail)) {
		alert(1, "[1][Couldn't start EBackup.][ OK ]");
		return;
	}
	pf_debug("EBACKUPACC starts EBackup");
}

#define AW 42			/* the window's width, characters */

/* the design's window: the last backup and the next, the one busy_job with its share, and its buttons */
static void opened(void)
{
	DLGB b;
	OBJECT *t;
	static char l_next[80], l_now[80], l_last[80], l_detail[80];
	short o_now, o_stop, o_open, o_ok, o_bar = -1, r, k;
	long when;
	pf_debug("EBACKUPACC opened");
	opened_once = 1;
	bg_opened();
	settings();
	if (told[0]) {
		alert(1, "[3][%s][ OK ]", told);
		told[0] = 0;
	}
	if (!nsets) {
		alert(1, "[1][E-Backup has no sets yet:|make one in EBackup.][ OK ]");
		return;
	}
	str_copy(l_last, last_line[0] ? last_line : "Last: none since the Atari started", sizeof(l_last));
	str_copy(l_detail, last_detail, sizeof(l_detail));
	k = next_set(&when);
	if (k >= 0) {
		char w[24];
		when_words(when, w, sizeof(w));
		snprintf(l_next, sizeof(l_next), "Next: %s, %s", sets[k]->name, w);
	} else
		str_copy(l_next, "Next: none: every set is by hand", sizeof(l_next));
	if (busy_job) {
		long all = (long)job.scan.send_bytes, done = (long)(job.bytes_sent + job.bytes_safe);
		int pc = job.state < XS_SEND || all <= 0 ? 0 : (int)(done / (all / 100 + 1));
		snprintf(l_now, sizeof(l_now), "Now: %s... %d%%", job_name, pc > 100 ? 100 : pc);
	} else
		l_now[0] = 0;
	if (!db_alloc(&b, 16, 4, 0, 0, 0))
		return;
	{
		/* the Now line and its bar only while a backup runs: the buttons under the last line shown */
		short by = busy_job ? 9 : 6;
		db_begin(&b, AW, (short)(by + 2));
		db_band(&b, AW, " E-Backup");
		db_text(&b, 2, 2, l_last);
		db_text(&b, 2, 3, l_detail);
		db_text(&b, 2, 4, l_next);
		if (busy_job) {
			long all = (long)job.scan.send_bytes, done = (long)(job.bytes_sent + job.bytes_safe);
			short w = (short)(job.state < XS_SEND || all <= 0 ? 0 : (done / (all / (AW - 4) + 1)));
			db_text(&b, 2, 6, l_now);
			db_add(&b, G_BOX, 0, 0, 0x00011100L, 2, 7, AW - 4, 1);
			if (w > AW - 4)
				w = AW - 4;
			if (w > 0)
				o_bar = db_add(&b, G_BOX, 0, 0, 0x00011171L, 2, 7, w, 1);
		}
		o_now = db_button(&b, 2, by, 13, "Back up now", SELECTABLE | EXIT);
		o_stop = db_button(&b, 16, by, 6, "Stop", SELECTABLE | EXIT);
		o_open = db_button(&b, 23, by, 12, "Open EBackup", SELECTABLE | EXIT);
		o_ok = db_button(&b, AW - 6, by, 4, "OK", SELECTABLE | EXIT | DEFAULT);
	}
	db_end(&b);
	t = b.tree;
	(void)o_bar;
	if (busy_job)
		t[o_now].ob_state |= DISABLED;
	else
		t[o_stop].ob_state |= DISABLED;
	if (!can_start())
		t[o_open].ob_state |= DISABLED;
	dlg_name("E-Backup");
	r = dlg_modal(t, -1, o_ok);
	db_free(&b);
	if (r == o_stop && busy_job) {
		conn_stop = 1;
		while (step())
			;
	} else if (r == o_now && !busy_job) {
		/* the set due next, or the first set: now, in the background */
		asked = k >= 0 ? k : 0;
		opened_once = 1;
		bg_opened();
	} else if (r == o_open)
		start_program();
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
				if (msg[4] == menu_id)
					opened();
				break;
			case AC_CLOSE:
				twin_reset();
				break;
			default:
				if (av_message(msg, &va) == AV_START)
					opened();
				break;
			}
		}
		/* on plain TOS EBackup backs up while it runs; once it has ended, its sets and their LAST= are read
		   again. Where the system multitasks the two run alongside: the program hands its backups here */
		prg = !par && twin_prg() >= 0;
		if (prg)
			prg_ran = 1;
		else if (prg_ran) {
			prg_ran = 0;
			reread = 1;
		}
		tell_running();
		if (prg || !may_work())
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
			begin(k);
			continue;		/* the start a turn of its own */
		}
		while (step() && bg_more())
			;
	}
}
