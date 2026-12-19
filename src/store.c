/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * store.c - EBACKUP.INF (store.h), in EFTP's way (its src/store.c): read
 * once at the start, the [OPTIONS] keys and each [SET] part; written whole
 * from the settings, each with its note, and only when the settings' sum is
 * not the one read or last written (guidelines 6.1). The keys in any case.
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "store.h"
#include "sched.h"
#include "plat.h"
#include "util.h"

OPT opt;
BSET *sets[MAXSET];
short nsets;

static char inf_path[220];
static unsigned long saved_sum;
static long saved_len = -1;
static void settings_sum(unsigned long *sum, long *len);

static void defaults(const char *machine)
{
	memset(&opt, 0, sizeof(opt));
	str_copy(opt.atari, machine && *machine ? machine : "Atari", sizeof(opt.atari));
	opt.keep = 5;
	opt.clearbit = 1;
	opt.datesize = 1;
	opt.atstart = 0;
	opt.askover = 1;
	opt.gateport = 8980;
	opt.pane_w = 200;
	opt.font_id = 1;
	opt.font_pt = 0;	/* the system font at the screen's size */
	str_copy(opt.font_name, "System", sizeof(opt.font_name));
}

static short inum(const char *v, short lo, short hi, short def)
{
	long n;
	char *end;
	if (!*v)
		return def;
	n = strtol(v, &end, 10);
	if (*end || n < lo || n > hi)
		return def;
	return (short)n;
}

static void shorts(const char *v, short *out, int n)
{
	int i;
	for (i = 0; i < n; i++) {
		out[i] = (short)strtol(v, (char **)&v, 10);
		if (*v != ',')
			break;
		v++;
	}
}

BSET *set_new(void)
{
	BSET *s;
	if (nsets >= MAXSET || !(s = calloc(1, sizeof(BSET))))
		return 0;
	s->when = W_HAND;
	s->at_h = 18;
	s->every = 4;
	sets[nsets++] = s;
	return s;
}

void set_delete(BSET *s)
{
	short i;
	for (i = 0; i < nsets; i++)
		if (sets[i] == s) {
			memmove(&sets[i], &sets[i + 1], (nsets - i - 1) * sizeof(BSET *));
			nsets--;
			free(s);
			return;
		}
}

/* a number of digits at *p, past spaces before it: -1 when there is none */
static long digits(const char **p)
{
	const char *s = *p;
	long n = 0;
	while (*s == ' ')
		s++;
	if (*s < '0' || *s > '9')
		return -1;
	while (*s >= '0' && *s <= '9' && n < 1000)
		n = n * 10 + (*s++ - '0');
	*p = s;
	return n;
}

void when_parse(BSET *s, const char *v)
{
	const char *p = v + 5;
	long h, m, n;
	if (!strncasecmp(v, "daily", 5) && (h = digits(&p)) >= 0 && *p++ == ':' && (m = digits(&p)) >= 0 && !*p &&
	    h < 24 && m < 60) {
		s->when = W_DAILY;
		s->at_h = (short)h;
		s->at_m = (short)m;
	} else if (p = v + 5, !strncasecmp(v, "every", 5) && (n = digits(&p)) >= 1 && n <= 99 && !*p) {
		s->when = W_EVERY;
		s->every = (short)n;
	} else if (!strcasecmp(v, "start"))
		s->when = W_START;
	else
		s->when = W_HAND;
}

void when_text(const BSET *s, char *out, int size)
{
	if (s->when == W_DAILY)
		snprintf(out, size, "daily %02d:%02d", s->at_h, s->at_m);
	else if (s->when == W_EVERY)
		snprintf(out, size, "every %d", s->every);
	else
		snprintf(out, size, "%s", s->when == W_START ? "start" : "hand");
}

static void set_opt(const char *k, const char *v)
{
	if (!strcmp(k, "atari") && *v)
		str_copy(opt.atari, v, sizeof(opt.atari));
	else if (!strcmp(k, "keep"))
		opt.keep = inum(v, 1, 99, 5);
	else if (!strcmp(k, "clearbit"))
		opt.clearbit = inum(v, 0, 1, 1);
	else if (!strcmp(k, "datesize"))
		opt.datesize = inum(v, 0, 1, 1);
	else if (!strcmp(k, "atstart"))
		opt.atstart = inum(v, 0, 1, 0);
	else if (!strcmp(k, "askover"))
		opt.askover = inum(v, 0, 1, 1);
	else if (!strcmp(k, "sysfsel"))
		opt.sysfsel = inum(v, 0, 1, 0);
	else if (!strcmp(k, "gate"))
		str_copy(opt.gate, v, sizeof(opt.gate));
	else if (!strcmp(k, "gateport")) {
		/* 1 to 65535: past a short's range, so not inum */
		long n = strtol(v, (char **)&v, 10);
		opt.gateport = (unsigned short)(n >= 1 && n <= 65535 && !*v ? n : 8980);
	}
	else if (!strcmp(k, "program"))
		str_copy(opt.program, v, sizeof(opt.program));
	else if (!strcmp(k, "folder"))
		str_copy(opt.folder, v, sizeof(opt.folder));
	else if (!strcmp(k, "accmemkb"))
		opt.accmemkb = inum(v, 0, 16000, 0);
	else if (!strcmp(k, "accheapkb"))
		opt.accheapkb = inum(v, 0, 16000, 0);
	else if (!strcmp(k, "log"))
		opt.log = inum(v, 0, 1, 0);
	else if (!strcmp(k, "font")) {
		/* the family's FONT=name,points (EFTP's) */
		const char *c = strrchr(v, ',');
		long len = c ? (long)(c - v) : (long)strlen(v);
		if (len > (long)sizeof(opt.font_name) - 1)
			len = sizeof(opt.font_name) - 1;
		memcpy(opt.font_name, v, len);
		opt.font_name[len] = 0;
		opt.font_pt = c ? (short)atoi(c + 1) : 0;
		opt.font_id = !strcmp(opt.font_name, "System") || !opt.font_name[0] ? 1 : 0;	/* 0: by name, later */
	}
	else if (!strcmp(k, "natfeats"))
		opt.natfeats = inum(v, 0, 2, 0);	/* 2: each row the panes draw too (the rigs that read them) */
	else if (!strcmp(k, "window"))
		shorts(v, &opt.main_x, 4);
	else if (!strcmp(k, "panes"))
		shorts(v, &opt.pane_w, 1);
}

static void set_key(BSET *s, const char *k, const char *v)
{
	if (!strcmp(k, "name"))
		str_copy(s->name, v, sizeof(s->name));
	else if (!strcmp(k, "folder") && *v && s->nfolder < MAXFOLDER)
		str_copy(s->folder[s->nfolder++], v, FOLDERLEN);
	else if (!strcmp(k, "leaveout"))
		str_copy(s->leaveout, v, sizeof(s->leaveout));
	else if (!strcmp(k, "when"))
		when_parse(s, v);
	else if (!strcmp(k, "to"))
		str_copy(s->dest, v, sizeof(s->dest));
	else if (!strcmp(k, "last"))
		s->last = sched_parse(v);
}

const char *set_base(const BSET *s, unsigned short *port)
{
	static char base[FOLDERLEN + 8];
	if (s && s->dest[0]) {
		long n;
		snprintf(base, sizeof(base), "file:%s", s->dest);
		n = (long)strlen(base);
		if (n > 8 && base[n - 1] == '\\')		/* "file:D:\BACKUP\" -> without the last '\' ("D:\" stays) */
			base[n - 1] = 0;
		*port = 0;
		return base;
	}
	*port = opt.gateport;
	return opt.gate;
}

void store_init(const char *path, const char *machine)
{
	char *buf, *line, *next;
	BSET *cur = 0;
	short in_opts = 0;
	while (nsets)
		set_delete(sets[0]);
	defaults(machine);
	str_copy(inf_path, path, sizeof(inf_path));
	buf = pf_load(inf_path, 0);
	if (!buf) {
		saved_len = -1;		/* nothing there: written at the first save */
		return;
	}
	for (line = buf; line && *line; line = next) {
		char *eq, *k, *key, *val;
		long i;
		next = strchr(line, '\n');
		if (next)
			*next++ = 0;
		k = str_trim(line);
		if (*k == ';' || *k == '#' || !*k)
			continue;
		if (*k == '[') {
			in_opts = !strncasecmp(k, "[options]", 9);
			cur = !strncasecmp(k, "[set]", 5) ? set_new() : 0;
			continue;
		}
		if (!(eq = strchr(k, '=')))
			continue;
		*eq = 0;
		key = str_trim(k);
		val = str_trim(eq + 1);
		for (i = 0; key[i]; i++)
			if (key[i] >= 'A' && key[i] <= 'Z')
				key[i] = (char)(key[i] + 32);
		if (cur)
			set_key(cur, key, val);
		else if (in_opts)
			set_opt(key, val);
	}
	free(buf);
	settings_sum(&saved_sum, &saved_len);	/* as read: written again only when changed */
}

/* every setting a ';' line saying what it is, the setting, an empty line */
static void put_str(SBUF *b, const char *note, const char *key, const char *val)
{
	if (note) {
		sb_adds(b, "; ");
		sb_adds(b, note);
		sb_adds(b, "\r\n");
	}
	sb_adds(b, key);
	sb_adds(b, "=");
	sb_adds(b, val);
	sb_adds(b, "\r\n\r\n");
}

static void put_fmt(SBUF *b, const char *note, const char *key, const char *fmt, ...)
{
	char val[80];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(val, sizeof(val), fmt, ap);
	va_end(ap);
	put_str(b, note, key, val);
}

static void build_set(SBUF *b, short i);

/* the options' part of EBACKUP.INF */
static void build_options(SBUF *b)
{
	sb_adds(b, "; EBackup settings, written by EBACKUP.PRG. Lines starting with ; are notes.\r\n"
		   "; Most of these are set in Options > Settings; see EBACKUP.HYP (Help).\r\n"
		   "; 1 means on, 0 means off.\r\n\r\n[OPTIONS]\r\n\r\n");
	put_str(b, "this Atari's name: its backup sets on the Gateway are kept under it", "ATARI", opt.atari);
	put_fmt(b, "versions of each set kept on the Gateway (1-99)", "KEEP", "%d", opt.keep);
	put_fmt(b, "1 = a file's archive bit is cleared once the Gateway has it safe", "CLEARBIT", "%d", opt.clearbit);
	put_fmt(b, "1 = a file is also backed up when its date or size differs from the last backup",
		"DATESIZE", "%d", opt.datesize);
	put_fmt(b, "1 = the sets are backed up when EBackup starts", "ATSTART", "%d", opt.atstart);
	put_fmt(b, "1 = ask before a restore writes over a file", "ASKOVER", "%d", opt.askover);
	put_fmt(b, "1 = Add folder... and To a folder... use the system's file selector, 0 = the family's file dialog",
		"SYSFSEL", "%d", opt.sysfsel);
	put_str(b, "the Gateway's address (aera-gateway install backup on the AERA Gateway)", "GATE", opt.gate);
	put_fmt(b, "the Gateway's port for backups", "GATEPORT", "%u", opt.gateport);
	put_fmt(b, "1 = write EBACKUP.LOG (Options > Write a log)", "LOG", "%d", opt.log);
	/* only the test rigs write NATFEATS=1 or 2, in no Settings page; kept only where it was read (guidelines 6.5) */
	if (opt.natfeats)
		put_fmt(b, "1 = the emulator's console (NatFeats), 2 = each row drawn too, for EBackup's test rigs only",
			"NATFEATS", "%d",
			opt.natfeats);
	put_str(b, "EBACKUP.PRG, where the accessory's Open EBackup finds it (written by EBackup)", "PROGRAM", opt.program);
	if (opt.folder[0])
		put_str(b, "EBackup's folder: the program and its log (written by EBackup, or chosen in E-Backup's first ask)",
			"FOLDER", opt.folder);
	if (opt.accmemkb)
		put_fmt(b, "the accessory's memory, KB, as it last measured it (delete the line to start again)", "ACCMEMKB",
			"%d", opt.accmemkb);
	if (opt.accheapkb)
		put_fmt(b, "the accessory's memory, KB, to take at boot in place of what it measured", "ACCHEAPKB", "%d",
			opt.accheapkb);
	put_fmt(b, "the window: x,y,width,height in pixels; 0,0,0,0 = let EBackup place it", "WINDOW",
		"%d,%d,%d,%d", opt.main_x, opt.main_y, opt.main_w, opt.main_h);
	put_fmt(b, "the sets pane's width, in pixels", "PANES", "%d", opt.pane_w);
	put_fmt(b, "text font: its name (System = the system font), size in points (system font: 0, 8 small, 16 large)",
		"FONT", "%s,%d", opt.font_name[0] ? opt.font_name : "System", opt.font_pt);
}

/* a set's part */
static void build_set(SBUF *b, short i)
{
	const BSET *s = sets[i];
	short j;
	char w[24];
	{
		sb_adds(b, "; one [SET] part per backup set, up to 16; Backup > New set... makes one\r\n[SET]\r\n\r\n");
		put_str(b, "the set's name", "NAME", s->name);
		for (j = 0; j < s->nfolder; j++)
			put_str(b, j ? 0 : "a folder backed up with all in it (C:\\DOCS), or files in one folder (C:\\*.ACC); one line each",
				"FOLDER", s->folder[j]);
		put_str(b, "what is left out: names of files and folders, * and ? allowed", "LEAVEOUT", s->leaveout);
		when_text(s, w, sizeof(w));
		put_str(b, "when: hand, daily 18:00, every 4 (hours) or start", "WHEN", w);
		put_str(b, "where it is backed up: empty for the Gateway, or a folder on a drive (D:\\BACKUP)", "TO", s->dest);
		{
			char t[20];
			sched_text(s->last, t, sizeof(t));
			put_str(b, "its last backup, which the schedule counts from (written by EBackup)", "LAST", t);
		}
	}
}

static void build(SBUF *b)
{
	short i;
	build_options(b);
	for (i = 0; i < nsets; i++)
		build_set(b, i);
}

/* the sum of what EBACKUP.INF keeps (EFTP's way: h * 33 by a shift and an add, no multiply) */
static unsigned long sum_h;
static long sum_n;

static void sum_bytes(const void *p, long n)
{
	const unsigned char *c = p;
	while (n-- > 0)
		sum_h = ((sum_h << 5) + sum_h) ^ *c++;
	sum_n++;
}

static void sum_str(const char *t)
{
	sum_bytes(t, (long)strlen(t) + 1);
}

#define SUM(v) sum_bytes(&(v), (long)sizeof(v))

static void settings_sum(unsigned long *sum, long *len)
{
	short i, j;
	sum_h = 5381;
	sum_n = 0;
	sum_str(opt.atari);
	SUM(opt.keep);
	SUM(opt.clearbit);
	SUM(opt.datesize);
	SUM(opt.atstart);
	SUM(opt.askover);
	SUM(opt.sysfsel);
	sum_str(opt.gate);
	SUM(opt.gateport);
	SUM(opt.log);
	sum_str(opt.program);
	sum_str(opt.folder);
	SUM(opt.accmemkb);
	SUM(opt.accheapkb);
	SUM(opt.natfeats);
	SUM(opt.main_x);
	SUM(opt.main_y);
	SUM(opt.main_w);
	SUM(opt.main_h);
	SUM(opt.pane_w);
	sum_str(opt.font_name);
	SUM(opt.font_pt);
	SUM(nsets);
	for (i = 0; i < nsets; i++) {
		const BSET *s = sets[i];
		sum_str(s->name);
		SUM(s->nfolder);
		for (j = 0; j < s->nfolder; j++)
			sum_str(s->folder[j]);
		sum_str(s->leaveout);
		SUM(s->when);
		sum_str(s->dest);
		SUM(s->last);
		if (s->when == W_DAILY) {
			SUM(s->at_h);
			SUM(s->at_m);
		} else if (s->when == W_EVERY)
			SUM(s->every);
	}
	*sum = sum_h;
	*len = sum_n;
}

/* store_save_step's file, between its turns (-1: none open), and the text as it is made: the options in a
   turn, then two sets a turn (an 8 MHz ST took 110-125 ms for six sets in one turn, 10 Dec 2026) */
static int step_h = -1;
static unsigned long step_sum;
static long step_len;
static SBUF step_b;
static short step_set = -1;		/* the next set to add; -1: nothing being made */

int store_save_step(void)
{
	long w, len;
	if (step_h >= 0) {
		/* the second turn: closed, and renamed over EBACKUP.INF */
		int r = pf_wclose(step_h, inf_path, 1);
		step_h = -1;
		if (r == 0) {
			saved_sum = step_sum;
			saved_len = step_len;
		}
		return 0;
	}
	if (step_set < 0) {
		settings_sum(&step_sum, &step_len);
		if (step_len == saved_len && step_sum == saved_sum)
			return 0;
		sb_init(&step_b);
		build_options(&step_b);
		step_set = 0;
		return 1;
	}
	if (step_set < nsets) {
		build_set(&step_b, step_set++);
		if (step_set < nsets)
			build_set(&step_b, step_set++);
		return 1;
	}
	step_set = -1;
	if (!step_b.s || (step_h = pf_wopen(inf_path)) < 0) {
		sb_free(&step_b);
		step_h = -1;
		return 0;
	}
	len = step_b.len;
	w = pf_wwrite(step_h, step_b.s, len);
	sb_free(&step_b);
	if (w != len) {
		pf_wclose(step_h, inf_path, 0);
		step_h = -1;
		return 0;
	}
	return 1;
}

int store_save(void)
{
	SBUF b;
	unsigned long sum;
	long len;
	int r;
	if (step_set >= 0) {
		sb_free(&step_b);	/* a save in turns, not yet written: this one writes all */
		step_set = -1;
	}
	if (step_h >= 0)
		store_save_step();	/* a save in turns: finished first */
	settings_sum(&sum, &len);
	if (len == saved_len && sum == saved_sum)
		return 0;
	sb_init(&b);
	build(&b);
	r = b.s ? pf_save(inf_path, b.s, b.len) : -1;
	sb_free(&b);
	if (r != 0)
		return r < 0 ? r : -1;
	saved_sum = sum;
	saved_len = len;
	return 1;
}
