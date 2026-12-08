/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * files.c - the right pane: the chosen set compared with its last backup,
 * as the design shows it, a folder at a time: its folders ("LETTERS\" and
 * how many in it changed, or Same) and its files, each New, Changed,
 * Deleted or Same, with its size and date (decided 8 Dec 2026). A double
 * click or Return opens a folder, Backspace or ".." goes up. With several
 * roots the top shows each root as a folder. Rows are selected as EFTP's
 * file panes' are (5.8: on the press; Shift or Control adds; ^A all); the
 * selection is what Restore takes.
 *
 * The view is made once a folder is opened (one pass over the walk's
 * files and the manifest's deleted ones), never as it is drawn.
 */
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "ui.h"
#include "colours.h"
#include "click.h"
#include "util.h"

typedef struct {
	const char *name;		/* the last part of its path (in the walk's or the manifest's text) */
	const char *path;		/* the whole path (a folder: up to its backslash, in dir_pool) */
	long size;
	unsigned short date;
	short mark;			/* SM_*, or -1 a folder */
	long changed;			/* a folder: entries in it that are not Same */
} ROW;

static const SCAN *sc;			/* Compare's result (job.c keeps it), or 0 */
static const MANIFEST *mn;
static char here[300];			/* the folder shown, "C:\DOCS\"; "" the roots */
static ROW *row;
static long nrow, caprow;
static char *dir_pool;			/* the folders' paths of the view */
static long dir_len, dir_cap;
static unsigned char *sel;
static long nsel, cur = -1, anchor = -1;

/* the Ver. column: how many versions on the Gateway hold each path (/v1/counts, sorted by path) */
static char *cnt_text;
static const char **cnt_path;
static short *cnt_n;
static long ncnt;

static const char *const mark_word[4] = { "Same", "New", "Changed", "Deleted" };	/* the design's */

long files_selected(void)
{
	return sc ? nsel : -1;
}

/* the path's part below here, or 0 when it isn't below it */
static const char *below(const char *path)
{
	size_t n = strlen(here);
	if (!n)
		return path;
	return strncmp(path, here, n) ? 0 : path + n;
}

static ROW *add_row(void)
{
	if (nrow == caprow) {
		long cap = caprow ? caprow * 2 : 64;
		ROW *n = realloc(row, cap * sizeof(ROW));
		if (!n)
			return 0;
		row = n;
		caprow = cap;
	}
	memset(&row[nrow], 0, sizeof(ROW));
	return &row[nrow++];
}

/* the folder's row for a path's next part (made once), "LETTERS\" */
static ROW *folder_row(const char *rest, size_t n, const char *path)
{
	long i;
	ROW *r;
	size_t full = (size_t)(rest - path) + n + 1;
	for (i = 0; i < nrow; i++)
		if (row[i].mark < 0 && !strncmp(row[i].path, path, full))
			return &row[i];
	if (dir_len + (long)full + 1 > dir_cap) {
		/* the pool is made big enough before the pass (view()), so this is never reached */
		return 0;
	}
	r = add_row();
	if (!r)
		return 0;
	memcpy(dir_pool + dir_len, path, full);
	dir_pool[dir_len + full] = 0;
	r->path = dir_pool + dir_len;
	r->name = r->path + (rest - path);
	dir_len += (long)full + 1;
	r->mark = -1;
	return r;
}

static void one(const char *path, long size, unsigned short date, short mark)
{
	const char *rest = below(path), *bs;
	if (!rest)
		return;
	if ((bs = strchr(rest, '\\')) != 0) {
		ROW *f = folder_row(rest, (size_t)(bs - rest), path);
		if (f && mark != SM_SAME)
			f->changed++;
		return;
	}
	{
		ROW *r = add_row();
		if (!r)
			return;
		r->name = rest;
		r->path = path;
		r->size = size;
		r->date = date;
		r->mark = mark;
	}
}

static int by_name(const void *a, const void *b)
{
	const ROW *x = a, *y = b;
	if ((x->mark < 0) != (y->mark < 0))
		return x->mark < 0 ? -1 : 1;	/* folders first */
	return strcmp(x->name, y->name);
}

/* the rows of the folder here */
static void view(void)
{
	long i, need = 1;
	nrow = 0;
	dir_len = 0;
	free(sel);
	sel = 0;
	nsel = 0;
	cur = anchor = -1;
	if (!sc)
		goto done;
	for (i = 0; i < sc->nf; i++)
		need += (long)strlen(sc->f[i].path) + 1;
	for (i = 0; mn && i < mn->n; i++)
		if (!mn->e[i].seen)
			need += (long)strlen(mn->e[i].path) + 1;
	if (need > dir_cap) {
		char *p = realloc(dir_pool, need);
		if (!p)
			goto done;
		dir_pool = p;
		dir_cap = need;
	}
	for (i = 0; i < sc->nf; i++)
		one(sc->f[i].path, sc->f[i].size, sc->f[i].date, sc->f[i].mark);
	for (i = 0; mn && i < mn->n; i++)
		if (!mn->e[i].seen)
			one(mn->e[i].path, mn->e[i].size, mn->e[i].date, SM_DELETED);
	qsort(row, nrow, sizeof(ROW), by_name);
	sel = calloc(nrow + 1, 1);
done:
	w_files.total = nrow + (here[0] ? 1 : 0);	/* ".." first, below the top */
	w_files.top = 0;
	win_sliders(&w_files);
	win_redraw(&w_files, 0);
}

void files_counts(char *text)
{
	long n = 0, i = 0;
	char *p;
	free(cnt_text);
	free(cnt_path);
	free(cnt_n);
	cnt_text = text;
	cnt_path = 0;
	cnt_n = 0;
	ncnt = 0;
	if (!text)
		return;
	for (p = text; *p; p++)
		n += *p == '\n';
	cnt_path = malloc((n + 1) * sizeof(char *));
	cnt_n = malloc((n + 1) * sizeof(short));
	if (!cnt_path || !cnt_n) {
		files_counts(0);
		return;
	}
	for (p = text; p && *p && i < n;) {
		char *nl = strchr(p, '\n'), *tab = strchr(p, '\t');
		if (nl)
			*nl = 0;
		if (tab) {
			cnt_n[i] = (short)atoi(p);
			cnt_path[i++] = tab + 1;
		}
		p = nl ? nl + 1 : 0;
	}
	ncnt = i;
	win_redraw(&w_files, 0);
}

/* a path's versions on the Gateway, 0 none (bytes compared as unsigned: the Gateway's order) */
static short versions_of(const char *path)
{
	long lo = 0, hi = ncnt - 1;
	while (lo <= hi) {
		long mid = (lo + hi) >> 1;
		int c = strcmp(cnt_path[mid], path);
		if (!c)
			return cnt_n[mid];
		if (c < 0)
			lo = mid + 1;
		else
			hi = mid - 1;
	}
	return 0;
}

long files_picked(const char **paths, long max)
{
	long k, n = 0;
	for (k = 0; sel && k < nrow && n < max; k++)
		if (sel[k])
			paths[n++] = row[k].path;
	return n;
}

const char *files_here(void)
{
	return here;
}

void files_show(const SCAN *s, const MANIFEST *m)
{
	sc = s;
	mn = m;
	here[0] = 0;
	/* one folder: its files at once, as the design shows (a mask's folder, "C:\*.ACC", too) */
	if (s && s->set.nroots == 1) {
		const char *r = s->set.roots[0], *last = strrchr(r, '\\');
		size_t n = last && (strchr(last, '*') || strchr(last, '?')) ? (size_t)(last - r) : strlen(r);
		if (n + 2 < sizeof(here)) {
			memcpy(here, r, n);
			here[n] = 0;
			if (!n || here[n - 1] != '\\')
				strcat(here, "\\");
		}
	}
	view();
}

/* the rows' first: ".." below the top */
static long first_row(void)
{
	return here[0] ? 1 : 0;
}

static void date_text(unsigned short d, char *out)
{
	snprintf(out, 9, "%02d.%02d.%02d", d & 31, (d >> 5) & 15, ((d >> 9) + 80) % 100);
}

static void draw(WIN *w, GRECT *clip)
{
	long i, end;
	short x0 = win_x0(w), cols = win_cols(w);
	short cn = 0, cs = cols - 32, cz = cols - 22, cd = cols - 14, cv = cols - 4;
	GRECT r;
	fill(clip, 0);
	text_ground = 0;
	if (cs < 12) {		/* narrow: the name and the state */
		cs = cols - 9;
		cz = cd = cv = -1;
	}
	if (clip->y < w->work.y + w->head_h) {	/* the column titles (the design's) */
		text_pen = pen[P_DIM];
		bold_at(x0 + cn * cw, w->work.y + 1, "Name", 4, 4, TX_LTR, 0);
		bold_at(x0 + cs * cw, w->work.y + 1, "State", 5, 5, TX_LTR, 0);
		if (cz >= 0) {
			bold_at(x0 + cz * cw, w->work.y + 1, "Size", 4, 4, TX_LTR, 0);
			bold_at(x0 + cd * cw, w->work.y + 1, "Date", 4, 4, TX_LTR, 0);
			bold_at(x0 + cv * cw, w->work.y + 1, "Ver.", 4, 4, TX_LTR, 0);
		}
		text_pen = 1;
		hline(w->work.x, w->work.x + w->work.w - 1, w->work.y + w->head_h - 2);
	}
	win_clip_rows(w, clip, &i, &end);
	for (; i < w->total && i < end; i++) {
		short y = w->work.y + w->head_h + (short)(i - w->top) * ch;
		long k = i - first_row();
		int lit = k >= 0 && sel && sel[k];
		short fl = lit ? TX_INVERSE : 0;
		char t[40];
		r.x = w->work.x;
		r.y = y;
		r.w = w->work.w;
		r.h = ch;
		if (lit)
			fill(&r, pen[P_SEL]);
		if (k < 0) {
			draw_arrow(x0 + cw / 2, y + 2, cw, ch - 4, 0, colour ? pen[P_DIM] : 1);
			text_at(x0 + 3 * cw, y, "..", 2, 2, 0);
		} else {
			const ROW *e = &row[k];
			long n = (long)strlen(e->name);
			if (e->mark < 0) {
				draw_folder(x0, y, lit);
				n = (long)(strchr(e->name, '\\') ? strchr(e->name, '\\') - e->name + 1 : n);
				text_at(x0 + 3 * cw, y, e->name, n, cs - 4, fl | TX_RIGHT);
				if (e->changed)
					snprintf(t, sizeof(t), "%ld changed", e->changed);
				else
					str_copy(t, "Same", sizeof(t));
			} else {
				draw_file(x0, y, lit);
				text_at(x0 + 3 * cw, y, e->name, n, cs - 4, fl | TX_RIGHT);
				str_copy(t, mark_word[e->mark], sizeof(t));
			}
			text_pen = lit ? 1 : e->mark == SM_SAME || (e->mark < 0 && !e->changed) ? pen[P_DIM] : 1;
			text_at(x0 + cs * cw, y, t, (long)strlen(t), cols - cs, fl | TX_LTR);
			if (cz >= 0 && e->mark >= 0) {
				size_str(e->size, t, sizeof(t));
				text_at(x0 + cz * cw, y, t, (long)strlen(t), 8, fl | TX_LTR);
				date_text(e->date, t);
				text_at(x0 + cd * cw, y, t, 8, 8, fl | TX_LTR);
				{
					short v = versions_of(e->path);	/* the design's Ver.: "-" none yet */
					if (v)
						snprintf(t, sizeof(t), "%d", v);
					else
						str_copy(t, "-", sizeof(t));
					text_at(x0 + cv * cw, y, t, (long)strlen(t), 3, fl | TX_LTR);
				}
			}
			text_pen = 1;
		}
		if (!lit && i == cur + first_row() && cur >= 0 && w == win_focused())
			frame(&r, colour ? pen[P_SEL] : 1);
	}
	text_ground = -1;
}

static void open_folder(long k)
{
	const ROW *e = &row[k];
	size_t n = (size_t)(strchr(e->name, '\\') - e->path) + 1;
	if (e->mark >= 0 || n >= sizeof(here))
		return;
	memcpy(here, e->path, n);
	here[n] = 0;
	view();
}

static void go_up(void)
{
	long n = (long)strlen(here);
	if (!n || (sc && sc->set.nroots == 1 && !strncmp(here, sc->set.roots[0], n - 1) &&
		   strlen(sc->set.roots[0]) <= (size_t)n))
		return;			/* the one root's folder is the top */
	for (n -= 2; n >= 0 && here[n] != '\\'; n--)
		;
	/* a root ("C:\DOCS\") goes to the top, where the roots are */
	{
		short r;
		const SCANSET *w = sc ? &sc->set : 0;
		for (r = 0; w && r < w->nroots; r++)
			if (!strncmp(here, w->roots[r], strlen(w->roots[r])) && strlen(here) == strlen(w->roots[r]) + 1)
				n = -1;
	}
	here[n >= 0 ? n + 1 : 0] = 0;
	view();
}

static void select_one(long k)
{
	long old = cur;
	if (!sel || k < 0 || k >= nrow)
		return;
	memset(sel, 0, nrow);
	sel[k] = 1;
	nsel = 1;
	cur = anchor = k;
	win_batch(1);
	win_ensure_visible(&w_files, k + first_row());
	if (old >= 0)
		win_redraw_lines(&w_files, old + first_row(), 1);
	win_redraw_lines(&w_files, k + first_row(), 1);
	win_batch(0);
}

void files_select_all(void)
{
	long k;
	if (!sel)
		return;
	for (k = 0; k < nrow; k++)
		sel[k] = 1;
	nsel = nrow;
	win_redraw(&w_files, 0);
}

static void click(WIN *w, short mx, short my, short clicks, short kstate)
{
	long i = w->top + (my - w->work.y - w->head_h) / ch, k = i - first_row();
	short dbl, t, dx, dy;
	GRECT r;
	(void)clicks;
	if (my < w->work.y + w->head_h || i >= w->total)
		return;
	if (k >= 0 && (kstate & (K_LSHIFT | K_RSHIFT | K_CTRL)) && sel) {
		if ((kstate & K_CTRL) && anchor >= 0) {
			long a = anchor < k ? anchor : k, b = anchor < k ? k : anchor;
			for (; a <= b; a++)
				if (!sel[a]) {
					sel[a] = 1;
					nsel++;
				}
		} else {
			sel[k] = !sel[k];
			nsel += sel[k] ? 1 : -1;
			anchor = k;
		}
		cur = k;
		win_redraw(w, 0);
		menu_update();
		return;
	}
	dbl = (short)press_double((short)(0x1000 | (i & 0xfff)), mx, my);
	t = (short)press_update_begin();
	win_pressing(1);
	if (k >= 0)
		select_one(k);
	win_pressing(0);
	press_update_end(t);
	r.x = w->work.x;
	r.y = w->work.y + w->head_h + (short)((i - w->top) * ch);
	r.w = w->work.w;
	r.h = ch;
	if (press_track(&r, mx, my, 0, win_message, &dx, &dy) == PRESS_IN && dbl) {
		if (k < 0)
			go_up();
		else if (row[k].mark < 0)
			open_folder(k);
		else
			ui_command(C_RESTORE);	/* a file's double click: its versions (decided 8 Dec 2026) */
	}
}

/* a compared file's or folder's menu (decided 8 Dec 2026): Restore... */
static void rclick(WIN *w, short mx, short my)
{
	long i = w->top + (my - w->work.y - w->head_h) / ch, k = i - first_row();
	char lab[28];
	const char *p[1];
	if (k < 0 || k >= nrow)
		return;
	if (!sel[k])
		select_one(k);
	snprintf(lab, sizeof(lab), "%sRestore...       ^R", job_can(C_RESTORE) ? "" : "~");
	p[0] = lab;
	if (popup_m(mx, my, p, 1) == 0)
		ui_command(C_RESTORE);
}

static int key(WIN *w, short kstate, short k)
{
	short scan = KEY_SCAN(k);
	int sh = key_shift(kstate, k);
	long rows = win_rows(w), page = rows > 1 ? rows - 1 : 1;
	if (!nrow)
		return scan == 0x0e ? (go_up(), 1) : 0;
	switch (scan) {
	case 0x48:
		select_one(cur < 0 ? 0 : cur - (sh ? page : 1) < 0 ? 0 : cur - (sh ? page : 1));
		return 1;
	case 0x50:
		select_one(cur < 0 ? 0 : cur + (sh ? page : 1) >= nrow ? nrow - 1 : cur + (sh ? page : 1));
		return 1;
	case 0x47:
		select_one(sh ? nrow - 1 : 0);
		return 1;
	case 0x1c:
	case 0x72:
		if (cur >= 0 && row[cur].mark < 0)
			open_folder(cur);
		else if (cur >= 0)
			ui_command(C_RESTORE);
		return 1;
	case 0x0e:	/* Backspace: up */
		go_up();
		return 1;
	case 0x52:	/* Insert: the row's menu (D16) */
		if (cur >= 0) {
			long r = cur + first_row() - w->top;
			rclick(w, w->work.x + 4 * cw, w->work.y + w->head_h + (short)(r < 0 ? 0 : r) * ch + ch / 2);
		}
		return 1;
	}
	return 0;
}

void files_init(void)
{
	w_files.pane = 1;
	w_files.h = -1;
	w_files.draw = draw;
	w_files.click = click;
	w_files.rclick = rclick;
	w_files.key = key;
	w_files.head_h = ch + 3;
}
