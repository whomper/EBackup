/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * versions.c - Restore... from the window (decided 8 Dec 2026): what is
 * chosen (the compared files and folders selected, else the whole set),
 * its versions on the Gateway in the design's dialog ("BUDGET.XLS: 4
 * versions", the one on the Atari now marked, To its place or To a
 * folder...), then the chosen version's files handed to job.c, which runs
 * src/restore.c a step a turn and asks before writing over a file.
 */
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "ui.h"
#include "dlgbuild.h"
#include "dialog.h"
#include "filepick.h"
#include "conn.h"
#include "http.h"
#include "localgate.h"
#include "util.h"

#define MAXV 99			/* versions listed (Keep up to 99) */
#define VROWS 8			/* rows shown at once */
#define DW 51			/* the dialog's width, characters: a row (DW - 7) holds the longest, "10.12.26 08:05
				   1016 bytes  on the Atari now", 44 (at 44 wide the mark was cut, 10 Dec 2026) */

typedef struct {
	char version[24];
	long size;
	unsigned short date, time;	/* a file's (its history) */
	char text[DW - 6];		/* a row, as listed */
} VROW;

static VROW *vr;
static short nv;
static char fp_dir[FP_PATH], fp_recent[FP_RECENT][FP_PATH];

/* a GET of the Gateway's, its answer in body: 1 when 200 */
static int ask(const char *what, const BSET *set, const char *v, const char *p, SBUF *body, long max)
{
	char url[600], err[100];
	HTTPREQ q;
	HTTPRESP rs;
	int ok;
	set_url(set, what, url, sizeof(url));
	if (v)
		url_add(url, sizeof(url), "v", v);
	if (p)
		url_add(url, sizeof(url), "p", p);
	memset(&q, 0, sizeof(q));
	q.url = url;
	q.flags = HTTP_ANY;
	q.timeout_ms = 15000;
	sb_init(body);
	busy(1);
	ok = gate_request(&q, body, max, &rs, err, sizeof(err)) && rs.status == 200;
	busy(0);
	conn_stop = 0;
	if (!ok) {
		sb_free(body);
		where_alert(set);
	}
	return ok;
}

/* "2026-12-08_180000" (-NNN after it, a second backup in that second) as "08.12.26 18:00" */
static void when_of(const char *v, char *out)
{
	if (strlen(v) < 15) {
		str_copy(out, v, 16);
		return;
	}
	snprintf(out, 16, "%.2s.%.2s.%.2s %.2s:%.2s", v + 8, v + 5, v + 2, v + 11, v + 13);
}

/* the versions, from /v1/history (one file: version size date time crc) or /v1/versions (version files bytes) */
static short read_versions(char *s, int file, const FSENT *now)
{
	short marked = 0;
	nv = 0;
	while (s && *s && nv < MAXV) {
		char *nl = strchr(s, '\n'), *f[5], w[16], sz[16];
		short k;
		VROW *r = &vr[nv];
		if (nl)
			*nl = 0;
		/* each field cut off before the next is looked for: looked for all first, every one found the
		   first tab, and a file's date and time were its size ("on the Atari now" never shown, 10 Dec 2026) */
		f[0] = s;
		for (k = 1; k < 5; k++)
			if ((f[k] = f[k - 1] ? strchr(f[k - 1], '\t') : 0))
				*f[k]++ = 0;
		if (f[1]) {
			str_copy(r->version, f[0], sizeof(r->version));
			if (file) {
				r->size = strtol(f[1], 0, 10);
				r->date = (unsigned short)strtol(f[2] ? f[2] : "0", 0, 10);
				r->time = (unsigned short)strtol(f[3] ? f[3] : "0", 0, 10);
			} else {
				r->size = f[2] ? strtol(f[2], 0, 10) : 0;
			}
			when_of(r->version, w);
			size_str(r->size, sz, sizeof(sz));
			snprintf(r->text, sizeof(r->text), "%s  %8s", w, sz);
			/* the newest version that is the file the Atari has (the design's "on the Atari now") */
			if (file && now && !marked && r->size == now->size && r->date == now->date &&
			    r->time == now->time) {
				str_copy(r->text + strlen(r->text), "  on the Atari now", sizeof(r->text) - strlen(r->text));
				marked = 1;
			}
			if (opt.natfeats >= 2) {
				char d[80];	/* for the rigs that read them (NATFEATS=2): the row as listed */
				snprintf(d, sizeof(d), "EBACKUP vrow %s\n", r->text);
				nf_debug(d);
			}
			nv++;
		}
		s = nl ? nl + 1 : 0;
	}
	return nv;
}

/* the design's dialog: the version chosen (its index), and *folder 1 for To a folder...; -1 Cancel */
static short versions_dialog(const char *name, short *folder)
{
	DLGB b;
	OBJECT *t;
	char title[DW + 8];
	short o_row[VROWS], o_up = -1, o_down = -1, o_place, o_folder, o_ok, o_cancel, i, r, top = 0, chosen = 0;
	short rows = nv < VROWS ? nv : VROWS, h = rows + 8;
	if (!db_alloc(&b, VROWS + 12, 10, 0, 0, 0))
		return -1;
	snprintf(title, sizeof(title), " %s: %d version%s", name, nv, nv == 1 ? "" : "s");
	db_begin(&b, DW, h);
	db_band(&b, DW, title);
	for (i = 0; i < rows; i++)
		o_row[i] = db_add(&b, G_STRING, TOUCHEXIT, 0, (long)vr[i].text, 2, 2 + i, DW - 7, 1);
	if (nv > VROWS) {
		o_up = db_button(&b, DW - 4, 2, 2, "\x01", TOUCHEXIT);
		o_down = db_button(&b, DW - 4, 1 + VROWS, 2, "\x02", TOUCHEXIT);
	}
	o_place = db_button(&b, 2, rows + 3, 16, "To its place", SELECTABLE | RBUTTON | TOUCHEXIT);
	o_folder = db_button(&b, 20, rows + 3, 16, "To a folder...", SELECTABLE | RBUTTON | TOUCHEXIT);
	o_cancel = db_button(&b, DW - 26, rows + 5, 11, "Cancel", SELECTABLE | EXIT);
	o_ok = db_button(&b, DW - 13, rows + 5, 11, "Restore", SELECTABLE | EXIT | DEFAULT);
	db_end(&b);
	t = b.tree;
	t[*folder ? o_folder : o_place].ob_state |= SELECTED;
	t[o_row[0]].ob_state |= SELECTED;
	dlg_name("Restore");
	run_open(t);
	for (;;) {
		r = run_do(t, -1, o_cancel);
		if (r < 0 || r == o_cancel) {
			chosen = -1;
			break;
		}
		if (r == o_ok) {
			*folder = (t[o_folder].ob_state & SELECTED) != 0;
			break;
		}
		if (r == o_up || r == o_down) {
			short nt = (short)(top + (r == o_up ? -1 : 1));
			t[r].ob_state &= ~SELECTED;
			dlg_draw(t, r);
			if (nt < 0 || nt + VROWS > nv)
				continue;
			top = nt;
			for (i = 0; i < rows; i++) {
				t[o_row[i]].ob_spec = (long)vr[top + i].text;
				t[o_row[i]].ob_state = (short)(top + i == chosen ? SELECTED : 0);
				dlg_draw(t, o_row[i]);
			}
			continue;
		}
		for (i = 0; i < rows; i++)
			if (r == o_row[i]) {
				short k;
				chosen = (short)(top + i);
				for (k = 0; k < rows; k++)
					if (t[o_row[k]].ob_state != (short)(k == i ? SELECTED : 0)) {
						t[o_row[k]].ob_state = (short)(k == i ? SELECTED : 0);
						dlg_draw(t, o_row[k]);
					}
			}
	}
	dlg_close();
	if (r > 0)
		t[r].ob_state &= ~SELECTED;
	db_free(&b);
	return chosen;
}

/* the chosen paths: the files' and folders' selected in the right pane (a folder's ends in "\"), else none (all) */
static const char *picked[512];
static short npicked;

static int wanted(const char *path)
{
	short i;
	if (!npicked)
		return 1;
	for (i = 0; i < npicked; i++) {
		size_t n = strlen(picked[i]);
		if (n && picked[i][n - 1] == '\\' ? !strncmp(path, picked[i], n) : !strcmp(path, picked[i]))
			return 1;
	}
	return 0;
}

/* the last part's name of a path ("LETTERS" of "C:\DOCS\LETTERS\") */
static void last_name(const char *p, char *out, int len)
{
	size_t n = strlen(p);
	const char *b;
	if (n && p[n - 1] == '\\')
		n--;
	for (b = p + n; b > p && b[-1] != '\\'; b--)
		;
	if ((long)(p + n - b) >= len)
		n = (size_t)(b - p) + (size_t)len - 1;
	memcpy(out, b, (size_t)(p + n - b));
	out[p + n - b] = 0;
}

void restore_start(void)
{
	BSET *s = sets_chosen();
	SBUF body;
	MANIFEST m;
	RESTORE *rs;
	FSENT now;
	char name[40], to[FP_PATH], where[FP_PATH];
	const char *strip = "";
	short folder = 0, k, file;
	int k2;
	long i, len;
	if (!s || !job_can(C_RESTORE))
		return;
	/* from the sets' pane (its menu, its keys) the whole set; from the files' pane what is selected there */
	npicked = win_focused() == &w_sets ? 0 : (short)files_picked(picked, 512);
	file = npicked == 1 && picked[0][strlen(picked[0]) - 1] != '\\';
	if (!vr && !(vr = malloc(MAXV * sizeof(VROW)))) {
		alert(1, "[3][Not enough memory for|this set's list of files.][ OK ]");
		return;
	}
	if (!ask(file ? "history" : "versions", s, 0, file ? picked[0] : 0, &body, 1L << 15))
		return;
	read_versions(body.s, file, file && fs_stat(picked[0], &now) == 0 ? &now : 0);
	sb_free(&body);
	if (npicked == 1)
		last_name(picked[0], name, sizeof(name));
	else
		str_copy(name, s->name, sizeof(name));
	if (!nv) {
		if (s->dest[0])
			alert(1, "[1][%s isn't in|%s yet.][ OK ]", name, set_where(s));
		else
			alert(1, "[1][%s isn't on the|Gateway yet.][ OK ]", name);	/* decided 8 Dec 2026 */
		return;
	}
	k = versions_dialog(name, &folder);
	if (k < 0)
		return;
	if (folder) {
		static const FP_SPEC spec = { "Restore to", FP_CHOOSE_OK, "No folder restored to yet", 0, 0, 0 };
		size_t n;
		if (!filepick_folder(&spec, fp_dir, fp_recent, to, sizeof(to), 0))
			return;
		n = strlen(to);
		if (n && to[n - 1] != '\\' && n + 1 < sizeof(to))
			strcat(to, "\\");
		/* below the folder: what was chosen from the pane's folder down, a whole set from its drive's root down */
		strip = npicked ? files_here() : "";
	}
	if (!ask("manifest", s, vr[k].version, 0, &body, 0x7fffffffL))
		return;
	len = body.len;
	if (!man_parse(&m, sb_steal(&body), len)) {
		alert(1, "[3][Not enough memory for|this set's list of files.][ OK ]");
		return;
	}
	rs = job_restore_slot();
	{
		unsigned short port;
		const char *base = set_base(s, &port);
		k2 = rs_begin(rs, base, port, opt.atari, s->name, vr[k].version, opt.askover, 0);
	}
	if (k2 != 0) {
		man_free(&m);
		alert(1, "[3][Not enough memory for|this set's list of files.][ OK ]");
		return;
	}
	for (i = 0; i < m.n; i++) {
		const MENT *e = &m.e[i];
		char dest[FP_PATH + 128];
		if (!wanted(e->path))
			continue;
		if (folder) {
			size_t sn = strlen(strip);
			const char *rest = sn && !strncmp(e->path, strip, sn) ? e->path + sn :
					   e->path[1] == ':' ? e->path + 3 : e->path;
			snprintf(dest, sizeof(dest), "%s%s", to, rest);
		} else {
			str_copy(dest, e->path, sizeof(dest));
		}
		if (rs_add(rs, e->path, dest, e->size, e->date, e->time, e->attr, e->crc) < 0) {
			man_free(&m);
			rs_free(rs);
			alert(1, "[3][Not enough memory for|this set's list of files.][ OK ]");
			return;
		}
	}
	man_free(&m);
	/* the status line's "to C:\DOCS": the folder chosen, else the pane's folder or the set's one folder */
	if (folder)
		str_copy(where, to, sizeof(where));
	else if (npicked)
		str_copy(where, files_here(), sizeof(where));
	else if (s->nfolder == 1)
		str_copy(where, s->folder[0], sizeof(where));
	else
		where[0] = 0;
	len = (long)strlen(where);
	if (len > 3 && where[len - 1] == '\\')
		where[len - 1] = 0;
	job_restore(s, where);
}
