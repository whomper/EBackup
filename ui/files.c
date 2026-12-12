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
#include "text.h"
#include "bidi.h"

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
static unsigned char *flip;		/* rows only to be turned over by the draw under way (files_select_all) */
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

/* the walk gives a folder's files one after another: what the last file's folder came to is kept, and a file in
   the same folder is placed without looking at its path again (300 files' paths took an 8 MHz ST 295 ms, each
   compared with the folder shown and the folders' rows, 8 Dec 2026) */
static size_t here_len;
static const char *last_dir;		/* the last file's path: its folder is its first last_dlen bytes */
static size_t last_dlen;
static short last_in;			/* -1 not below here, 0 a file shown here, 1 in a folder row (last_row) */
static long last_row;

/* dir: a scanned file's (SFILE's dir: its folder's length, SF_FIRST at the first of a folder), or 0 for a
   Deleted entry from the manifest, whose folder is found from its path */
static void one(const char *path, long size, unsigned short date, short mark, unsigned short dir)
{
	size_t dl;
	if (dir && !(dir & SF_FIRST) && last_dir) {
		dl = last_dlen;		/* the walk's next file of the same folder */
	} else if (!dir && last_dir && !memcmp(path, last_dir, last_dlen) && !strchr(path + last_dlen, '\\')) {
		dl = last_dlen;		/* the same folder as the entry before */
	} else {
		const char *bs = dir ? path + (dir & SF_DIRLEN) - 1 : strrchr(path, '\\');
		dl = bs ? (size_t)(bs - path) + 1 : 0;
		last_dir = path;
		last_dlen = dl;
		if (dl < here_len || memcmp(path, here, here_len)) {
			last_in = -1;
		} else if (dl == here_len) {
			last_in = 0;
		} else {
			const char *rest = path + here_len;
			ROW *f = folder_row(rest, (size_t)(strchr(rest, '\\') - rest), path);
			last_in = f ? 1 : -1;
			last_row = f ? (long)(f - row) : 0;
		}
	}
	if (last_in < 0)
		return;
	if (last_in > 0) {
		if (mark != SM_SAME)
			row[last_row].changed++;
		return;
	}
	{
		ROW *r = add_row();
		if (!r)
			return;
		r->name = path + dl;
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

/* the folders' pool: every path's length, once a Compare (view() makes rows from it again and again) */
static long pool_need;
static short blank_due;			/* the pane emptied, to be drawn at the next turn (files_tick) */
static char title_due[40];		/* and its new name, "" none */
/* a Compare's rows (and the Ver. column after it) drawn a few at a time, one piece a turn, from the top: the
   pane whole took an 8 MHz ST some 180 ms, and a job's turns have 100 (the guidelines' Speed, 8 Dec 2026) */
#define PAINT_ROWS 5
static long paint_at = -1;		/* the next of the pane's rows on the screen to draw, -1 none */
static short progressive;		/* files_show's view: drawn so */

/* the rows of the folder here */
static void view(void)
{
	long i;
	nrow = 0;
	dir_len = 0;
	free(sel);
	sel = 0;
	nsel = 0;
	cur = anchor = -1;
	here_len = strlen(here);
	last_dir = 0;
	if (!sc)
		goto done;
	if (pool_need > dir_cap) {
		char *p = realloc(dir_pool, pool_need);
		if (!p)
			goto done;
		dir_pool = p;
		dir_cap = pool_need;
	}
	for (i = 0; i < sc->nf; i++)
		one(sc->f[i].path, sc->f[i].size, sc->f[i].date, sc->f[i].mark, sc->f[i].dir);
	last_dir = 0;
	for (i = 0; mn && i < mn->n; i++)
		if (!mn->e[i].seen)
			one(mn->e[i].path, mn->e[i].size, mn->e[i].date, SM_DELETED, 0);
	qsort(row, nrow, sizeof(ROW), by_name);
	sel = calloc(nrow + 1, 1);
done:
	w_files.total = nrow + (here[0] ? 1 : 0);	/* ".." first, below the top */
	w_files.top = 0;
	win_sliders(&w_files);
	paint_at = -1;
	if (sc && progressive)
		paint_at = 0;
	else if (sc)
		win_redraw(&w_files, 0);
	else
		blank_due = 1;	/* emptied: drawn at the next turn, not in the key's (another set chosen) */
}

void files_title(const char *name)
{
	str_copy(title_due, name, sizeof(title_due));
	blank_due = 1;
}

int files_pending(void)
{
	return blank_due || title_due[0] || paint_at >= 0;
}

int files_tick(void)
{
	if (title_due[0]) {
		/* the name a turn, the emptied pane the next: the two in one took an 8 MHz ST 65 ms (8 Dec 2026) */
		win_title(&w_files, title_due);
		title_due[0] = 0;
		return 1;
	}
	if (blank_due) {
		/* the emptied pane's rows a few a turn, as a folder's are (the pane whole in one took an 8 MHz ST
		   50 to 55 ms after a Compare, 9 Dec 2026); its column names stay as they are */
		blank_due = 0;
		paint_at = 0;
	}
	if (paint_at < 0)
		return 0;
	win_redraw_lines(&w_files, w_files.top + paint_at, PAINT_ROWS);
	paint_at += PAINT_ROWS;
	if (paint_at >= win_rows(&w_files))
		paint_at = -1;
	return 1;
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
	if (sc)
		paint_at = 0;		/* the Ver. column, a few rows a turn */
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
	long i;
	sc = s;
	mn = m;
	/* room for the folders' rows: a row a folder read, each path at most 512 bytes (scan.c's PATH_MAX_EB), and the Deleted
	   entries' own (each every path's length took an 8 MHz ST 35 ms for 300 files, 8 Dec 2026) */
	pool_need = 1 + (s ? (s->folders + s->set.nroots + 1) * 512L : 0);
	for (i = 0; s && m && i < m->n; i++)
		if (!m->e[i].seen)
			pool_need += (long)strlen(m->e[i].path) + 1;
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
	progressive = 1;
	view();
	progressive = 0;
}

/* the rows' first: ".." below the top */
static long first_row(void)
{
	return here[0] ? 1 : 0;
}

static void two(char *o, short v)
{
	o[0] = (char)('0' + v / 10);
	o[1] = (char)('0' + v % 10);
}

/* dd.mm.yy, by hand: snprintf's three numbers were a good part of a row's time on an ST */
static void date_text(unsigned short d, char *out)
{
	two(out, (short)(d & 31));
	out[2] = '.';
	two(out + 3, (short)((d >> 5) & 15));
	out[5] = '.';
	two(out + 6, (short)(((d >> 9) + 80) % 100));
	out[8] = 0;
}

static void draw(WIN *w, GRECT *clip)
{
	long i, end;
	short x0 = win_x0(w), cols = win_cols(w);
	/* State 8 wide ("Changed" and a space), Size 11 ("1012 bytes" and a space before the date: at 10 it ran
	   into the date, 10 Dec 2026), Date 10, Ver. the last 4; the name the rest */
	short cn = 0, cs = cols - 33, cz = cols - 25, cd = cols - 14, cv = cols - 4;
	int all_lit;
	GRECT r;
	if (flip) {
		/* only the rows that came on, turned over (files_select_all) */
		win_clip_rows(w, clip, &i, &end);
		for (; i < w->total && i < end; i++) {
			long k = i - first_row();
			short y = w->work.y + w->head_h + (short)(i - w->top) * ch, p[4];
			if (k < 0 || !flip[k])
				continue;
			p[0] = clip->x;
			p[2] = clip->x + clip->w - 1;
			p[1] = y > clip->y ? y : clip->y;
			p[3] = y + ch < clip->y + clip->h ? y + ch - 1 : clip->y + clip->h - 1;
			if (p[3] >= p[1])
				scr_xor(vdi_h, p);
		}
		text_forget();
		return;
	}
	{
		/* every row this piece shows selected and drawn by the VDI (colour; ^A): their ground in one fill, not
		   a fill a row (^A on a stock Falcon, 16 rows: 145-155 ms, its time 150; 8 Dec 2026) */
		long a, b;
		all_lit = sel && (colour || !scr_cpu_wins()) && clip->y >= w->work.y + w->head_h;
		win_clip_rows(w, clip, &a, &b);
		if (b > w->total)
			all_lit = 0;
		for (; all_lit && a < b; a++)
			if (a < first_row() || !sel[a - first_row()])
				all_lit = 0;
	}
	fill(clip, all_lit ? pen[P_SEL] : 0);
	text_ground = 0;
	if (cs < 10) {		/* narrow: the name and the state */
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
		/* a selected row in black and white on a 68000: drawn as any other, by the CPU's text, then turned over
		   by the CPU (scr_xor): the VDI's white text on black took an 8 MHz ST 12 ms more a row (a pane all
		   selected, ^A: 265 ms, 8 Dec 2026) */
		int xr = lit && !colour && scr_cpu_wins();
		int dl = lit && !xr, merge = 0;
		short fl = dl ? TX_INVERSE : 0;
		char t[40];
		r.x = w->work.x;
		r.y = y;
		r.w = w->work.w;
		r.h = ch;
		if (dl && !all_lit)
			fill(&r, pen[P_SEL]);
		if (k < 0) {
			draw_arrow(x0 + cw / 2, y + 2, cw, ch - 4, 0, colour ? pen[P_DIM] : 1);
			text_at(x0 + 3 * cw, y, "..", 2, 2, 0);
		} else {
			const ROW *e = &row[k];
			long n = (long)strlen(e->name);
			if (e->mark < 0) {
				draw_folder(x0, y, dl);
				n = (long)(strchr(e->name, '\\') ? strchr(e->name, '\\') - e->name + 1 : n);
				text_at(x0 + 3 * cw, y, e->name, n, cs - 4, fl | TX_RIGHT);
				if (e->changed)
					snprintf(t, sizeof(t), "%ld changed", e->changed);
				else
					str_copy(t, "Same", sizeof(t));
			} else {
				draw_file(x0, y, dl);
				/* a selected row drawn by the VDI (colour): its name and columns one text where the name reads
				   left to right (^A on a stock Falcon, 16 such rows: 155 ms, 8 Dec 2026) */
				merge = dl && cz >= 0 && n < cs - 4 && !bidi_has_rtl(e->name, (short)n);
				if (!merge)
					text_at(x0 + 3 * cw, y, e->name, n, cs - 4, fl | TX_RIGHT);
				str_copy(t, mark_word[e->mark], sizeof(t));
			}
			text_pen = dl ? 1 : e->mark == SM_SAME || (e->mark < 0 && !e->changed) ? pen[P_DIM] : 1;
			if (cz >= 0 && e->mark >= 0) {
				/* State, Size, Date and Ver. in one text: a text_at took an 8 MHz ST 1 ms before its first
				   character, four of them 4 ms a row (8 Dec 2026) */
				char line[48];
				short n = (short)(cols - cs), at, v = versions_of(e->path);	/* Ver.: "-" none yet */
				if (n > (short)sizeof(line))
					n = (short)sizeof(line);
				memset(line, ' ', n);
				at = (short)strlen(t);
				memcpy(line, t, at < n ? at : n);
				size_str(e->size, t, sizeof(t));
				at = (short)strlen(t);
				if (cz - cs + at <= n)
					memcpy(line + (cz - cs), t, at);
				date_text(e->date, t);
				if (cd - cs + 8 <= n)
					memcpy(line + (cd - cs), t, 8);
				at = (short)(cv - cs);
				if (at + 2 <= n) {
					if (!v)
						line[at++] = '-';
					if (v >= 10)
						line[at++] = (char)('0' + v / 10);
					if (v)
						line[at++] = (char)('0' + v % 10);
				}
				if (merge) {
					char all[128];
					short k = (short)(cs - 3), m = (short)(at < n ? at : n);
					if (k + m <= (short)sizeof(all)) {
						memset(all, ' ', k);
						memcpy(all, e->name, strlen(e->name));
						memcpy(all + k, line, m);
						text_at(x0 + 3 * cw, y, all, k + m, cols - 3, fl | TX_LTR);
					} else {
						text_at(x0 + 3 * cw, y, e->name, (long)strlen(e->name), cs - 4, fl | TX_RIGHT);
						text_at(x0 + cs * cw, y, line, m, cols - cs, fl | TX_LTR);
					}
				} else {
					text_at(x0 + cs * cw, y, line, at < n ? at : n, cols - cs, fl | TX_LTR);
				}
				if (opt.natfeats >= 2) {
					/* for the rigs that read them (NATFEATS=2): the row as drawn after the name; not at 1,
					   the speed rig's, whose ^A it slowed (175 ms on the reference Falcon, 12 Dec 2026) */
					char d[100];
					snprintf(d, sizeof(d), "EBACKUP row %s|%.*s\n", e->name, at < n ? at : n, line);
					nf_debug(d);
				}
			} else {
				text_at(x0 + cs * cw, y, t, (long)strlen(t), cols - cs, fl | TX_LTR);
			}
			text_pen = 1;
		}
		if (xr) {
			short p[4];
			p[0] = r.x;
			p[1] = r.y;
			p[2] = r.x + r.w - 1;
			p[3] = r.y + r.h - 1;
			scr_xor(vdi_h, p);
			text_forget();	/* (it leaves the writing mode MD_REPLACE) */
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
	/* in black and white on a 68000 the rows that come on are only turned over (draw()'s flip pass): drawn
	   again, the pane's text took an 8 MHz ST 180 ms, at 0.15 ms a character (8 Dec 2026) */
	if (!colour && scr_cpu_wins() && (flip = calloc(nrow + 1, 1)) != 0) {
		GRECT a = w_files.work;
		short redo = 0;
		for (k = 0; k < nrow; k++)
			if (!sel[k]) {
				flip[k] = 1;
				redo |= k == cur;	/* the cursor's frame: that row drawn again after */
				sel[k] = 1;
			}
		nsel = nrow;
		a.y += w_files.head_h;
		a.h -= w_files.head_h;
		win_redraw(&w_files, &a);
		free(flip);
		flip = 0;
		if (redo)
			win_redraw_lines(&w_files, cur + first_row(), 1);
		return;
	}
	/* elsewhere the rows that come on drawn again, those already selected left as they are */
	{
		long run = -1;
		win_batch(1);
		for (k = 0; k <= nrow; k++) {
			int on = k < nrow && !sel[k];
			if (on && run < 0)
				run = k;
			if (!on && run >= 0) {
				long a;
				for (a = run; a < k; a++)
					sel[a] = 1;
				win_redraw_lines(&w_files, run + first_row(), k - run);
				run = -1;
			}
		}
		win_batch(0);
	}
	nsel = nrow;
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
