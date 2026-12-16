/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * sets.c - the left pane: the backup sets, as the design shows them, its
 * name and under it its folders and when it is backed up ("C:\DOCS, daily
 * 18:00"), on as many rows as the pane's width needs (cut at the divider
 * before, 16 Dec 2026). A click or the arrows choose a set (on the
 * press, guidelines 5.8); its double click or Return compares it; the
 * right button or Insert opens its menu (decided 8 Dec 2026). Drawn and
 * selected the way EFTP's file panes are (its ui/files.c).
 */
#include <string.h>
#include <stdio.h>
#include "ui.h"
#include "text.h"
#include "colours.h"
#include "click.h"
#include "util.h"

static short cur = -1;			/* the chosen set, or -1 */

/* each set's first row (its name), and the rows after the last set: the details wrapped to the pane's width, made
   once when the width or the sets change and kept (made again at each redraw, they took an 8 MHz ST's Tab 10 ms more
   and Back up now's key 20, 16 Dec 2026) */
#define DETAIL_ROWS 8			/* the most a set's details take */
#define DETAIL_MAX 300			/* a set's details, as the two rows had them */
static short first_row[MAXSET + 1];
static short lay_cols = -1;
static char det[MAXSET][DETAIL_MAX];	/* each set's details */
static short det_at[MAXSET][DETAIL_ROWS + 1];	/* where each of its rows begins, and its end */

static void detail(const BSET *s, char *out, int size);

static void layout(void)
{
	short k, cols = win_cols(&w_sets) - 1;
	long br[DETAIL_ROWS];
	first_row[0] = 0;
	for (k = 0; k < nsets; k++) {
		long n, len, j;
		char *t = det[k];
		detail(sets[k], t, DETAIL_MAX);
		len = (long)strlen(t);
		n = wrap_text(t, len, cols, br, DETAIL_ROWS);
		if (n < 1) {
			n = 1;
			br[0] = 0;
		}
		for (j = 0; j < n; j++)
			det_at[k][j] = (short)br[j];
		det_at[k][n] = (short)len;
		first_row[k + 1] = first_row[k] + 1 + (short)n;
	}
	lay_cols = cols + 1;
	w_sets.total = first_row[nsets];
}

/* the set a row is of (the sets are few: looked through) */
static short set_of(long row)
{
	short k = 0;
	while (k < nsets - 1 && first_row[k + 1] <= row)
		k++;
	return k;
}

static short rows_of(short k)
{
	return first_row[k + 1] - first_row[k];
}

BSET *sets_chosen(void)
{
	return cur >= 0 && cur < nsets ? sets[cur] : 0;
}

static void add(char *out, int size, const char *t)
{
	int n = (int)strlen(out);
	while (*t && n < size - 1)
		out[n++] = *t++;
	out[n] = 0;
}

static void two(char *t, int v)
{
	t[0] = (char)('0' + (v / 10) % 10);
	t[1] = (char)('0' + v % 10);
	t[2] = 0;
}

/* the second row: "C:\DOCS, C:\LETTERS, daily 18:00" (the design's words), ", to D:\BACKUP" after it for a
   set on a drive; built by appends, not snprintf: each call took an 8 MHz ST a millisecond and more, and the row is drawn
   on every choice (9 Dec 2026) */
static void detail(const BSET *s, char *out, int size)
{
	short i;
	char t[8];
	out[0] = 0;
	for (i = 0; i < s->nfolder; i++) {
		if (i)
			add(out, size, ", ");
		add(out, size, s->folder[i]);
	}
	if (s->nfolder)
		add(out, size, ", ");
	switch (s->when) {
	case W_DAILY:
		add(out, size, "daily ");
		two(t, s->at_h);
		add(out, size, t);
		add(out, size, ":");
		two(t, s->at_m);
		add(out, size, t);
		break;
	case W_EVERY:
		add(out, size, "every ");
		if (s->every >= 10) {
			two(t, s->every);
			add(out, size, t);
		} else {
			t[0] = (char)('0' + s->every);
			t[1] = 0;
			add(out, size, t);
		}
		add(out, size, " hours");
		break;
	case W_START:
		add(out, size, "at start");
		break;
	default:
		add(out, size, "by hand");
	}
	/* a set on a drive: its folder (decided 9 Dec 2026); a Gateway set as it was */
	if (s->dest[0]) {
		add(out, size, ", to ");
		add(out, size, s->dest);
	}
}

/* another set chosen in black and white on a 68000: the old set's two rows and the new one's only turned over,
   their words as they were (sets_choose); drawn again they took an 8 MHz ST 45 ms (8 Dec 2026) */
static short flip_a = -1, flip_b = -1;	/* the sets whose rows are turned over by the draw under way */

static void draw(WIN *w, GRECT *clip)
{
	long i, end;
	short x0 = win_x0(w), cols = win_cols(w);
	GRECT r;
	if (flip_a >= 0 || flip_b >= 0) {
		win_clip_rows(w, clip, &i, &end);
		for (; i < w->total && i < end; i++) {
			short y = w->work.y + w->head_h + (short)(i - w->top) * ch, p[4], k = set_of(i);
			if (k != flip_a && k != flip_b)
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
	fill(clip, 0);
	if (lay_cols != cols)
		layout();
	text_ground = 0;
	win_clip_rows(w, clip, &i, &end);
	for (; i < w->total && i < end; i++) {
		short k = set_of(i), line = (short)(i - first_row[k]);
		const BSET *s = sets[k];
		short y = w->work.y + w->head_h + (short)(i - w->top) * ch;
		int lit = k == cur;
		/* the chosen set's rows in black and white on a 68000: drawn plainly by the CPU, then turned over
		   (the VDI's white on black took an 8 MHz ST 15 ms a row more, 8 Dec 2026) */
		int xr = lit && !colour && scr_cpu_wins(), dl = lit && !xr;
		r.x = w->work.x;
		r.y = y;
		r.w = w->work.w;
		r.h = ch;
		if (dl)
			fill(&r, pen[P_SEL]);
		if (!line) {
			text_at(x0, y, s->name, (long)strlen(s->name), cols, (dl ? TX_INVERSE : 0) | TX_RIGHT);
		} else {
			/* the details' line-th row, as layout() wrapped them */
			const char *t = det[k];
			long a = det_at[k][line - 1], b = det_at[k][line];
			while (b > a && t[b - 1] == ' ')
				b--;
			text_pen = lit ? 1 : pen[P_DIM];
			text_at(x0 + cw, y, t + a, b - a, cols - 1, (dl ? TX_INVERSE : 0) | TX_LTR);
			text_pen = 1;
		}
		if (xr) {
			short p[4];
			p[0] = r.x;
			p[1] = r.y;
			p[2] = r.x + r.w - 1;
			p[3] = r.y + r.h - 1;
			scr_xor(vdi_h, p);
			text_forget();
		}
	}
	text_ground = -1;
}

/* the set chosen: its two rows and the old one's drawn, the right pane emptied (another set's files) */
void sets_choose(BSET *s)
{
	short k, old = cur;
	for (k = 0; k < nsets && sets[k] != s; k++)
		;
	if (k == nsets || k == cur)
		return;
	cur = k;
	win_batch(1);
	{
		long top = w_sets.top;
		win_ensure_visible(&w_sets, (long)first_row[cur + 1] - 1);
		win_ensure_visible(&w_sets, (long)first_row[cur]);
		if (old >= 0 && top == w_sets.top && !colour && scr_cpu_wins()) {
			flip_a = old;	/* (a scroll drew the pane whole: then drawn) */
			flip_b = cur;
		}
	}
	if (old >= 0)
		win_redraw_lines(&w_sets, (long)first_row[old], rows_of(old));
	win_redraw_lines(&w_sets, (long)first_row[cur], rows_of(cur));
	files_show(0, 0);
	files_title(s->name);	/* the right pane's name with its emptying, at the next turn */
	win_batch(0);
	flip_a = flip_b = -1;		/* (the toolbar's buttons from the next turn: main.c, toolbar_pending) */
	menu_update();
}

static void rclick(WIN *w, short mx, short my);

static void click(WIN *w, short mx, short my, short clicks, short kstate)
{
	long row = w->top + (my - w->work.y - w->head_h) / ch;
	short id, dbl, k, pu, dx, dy;
	GRECT r;
	(void)clicks;
	(void)kstate;
	if (row < 0 || row >= w->total)
		return;
	/* 5.8: chosen on the press; a double click's release on it compares */
	k = set_of(row);
	id = (short)(0x2000 | k);
	dbl = (short)press_double(id, mx, my);
	r.x = w->work.x;
	r.y = w->work.y + w->head_h + (short)((first_row[k] - w->top) * ch);
	r.w = w->work.w;
	r.h = rows_of(k) * ch;
	pu = (short)press_update_begin();
	win_pressing(1);
	sets_choose(sets[k]);
	win_pressing(0);
	press_update_end(pu);
	if (press_track(&r, mx, my, 0, win_message, &dx, &dy) == PRESS_IN && dbl)
		ui_command(C_COMPARE);
}

/* the set's menu (decided 8 Dec 2026): the bar's commands and keys (MENUS 3.2) */
static void rclick(WIN *w, short mx, short my)
{
	static const char *items[] = {
		"Back up now      ^B", "Compare          ^D", "Restore...       ^R", "-",
		"Edit set...      ^I", "Delete set...   Del"
	};
	static const short cmd[] = { C_BACKUP, C_COMPARE, C_RESTORE, 0, C_EDITSET, C_DELSET };
	char lab[6][28];
	const char *p[6];
	long row = w->top + (my - w->work.y - w->head_h) / ch;
	short i, r;
	if (row < 0 || row >= w->total)
		return;
	sets_choose(sets[set_of(row)]);
	for (i = 0; i < 6; i++) {
		/* '~' greys what can't apply (popup.h) */
		snprintf(lab[i], sizeof(lab[i]), "%s%s", cmd[i] && !job_can(cmd[i]) ? "~" : "", items[i]);
		p[i] = lab[i];
	}
	r = popup_m(mx, my, p, 6);
	if (r >= 0 && cmd[r])
		ui_command(cmd[r]);
}

static int key(WIN *w, short kstate, short k)
{
	short scan = KEY_SCAN(k), n = nsets;
	int sh = key_shift(kstate, k);
	(void)w;
	if (!n)
		return 0;
	switch (scan) {
	case 0x48:	/* up */
		sets_choose(sets[cur <= 0 ? 0 : sh ? 0 : cur - 1]);
		return 1;
	case 0x50:	/* down */
		sets_choose(sets[cur < 0 ? 0 : sh ? n - 1 : cur + 1 < n ? cur + 1 : n - 1]);
		return 1;
	case 0x47:	/* Clr/Home: first, shift: last */
		sets_choose(sets[sh ? n - 1 : 0]);
		return 1;
	case 0x1c:	/* Return: compare */
	case 0x72:
		ui_command(C_COMPARE);
		return 1;
	case 0x52:	/* Insert: the set's menu (D16) */
		if (cur >= 0) {
			long r = (long)first_row[cur] - w_sets.top;
			rclick(&w_sets, w_sets.work.x + 4 * cw, w_sets.work.y + w_sets.head_h + (short)(r < 0 ? 0 : r) * ch + ch / 2);
		}
		return 1;
	}
	return 0;
}

/* the sets as store.c has them now (one added, one gone, one edited) */
void sets_reload(void)
{
	if (cur >= nsets)
		cur = nsets - 1;
	if (cur < 0 && nsets)
		cur = 0;
	layout();
	win_title(&w_sets, "Backup sets");	/* the design's */
	win_title(&w_files, cur >= 0 ? sets[cur]->name : "");
	win_sliders(&w_sets);
	win_redraw(&w_sets, 0);
	files_show(0, 0);
	job_info();			/* the info line's count of sets */
	toolbar_redraw();
	menu_update();
}

/* the pane wider or narrower: the details wrapped again, the rows after them where they now are */
static void resized(WIN *w)
{
	long max;
	if (win_cols(w) == lay_cols)
		return;
	layout();
	max = w->total - win_rows(w);
	if (w->top > max)
		w->top = max > 0 ? max : 0;
}

void sets_init(void)
{
	w_sets.pane = 1;
	w_sets.h = -1;
	w_sets.draw = draw;
	w_sets.click = click;
	w_sets.rclick = rclick;
	w_sets.key = key;
	w_sets.resized = resized;
	w_sets.head_h = 0;
	str_copy(w_sets.title, "Backup sets", sizeof(w_sets.title));
}
