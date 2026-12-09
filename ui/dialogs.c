/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * dialogs.c - EBackup's dialogs, built with common's engines: Settings
 * (settings.c, guidelines 6.1: General, Backup, Gateway, decided 8 Dec
 * 2026), the Backup set dialog (dlgbuild.c, the design's words), Keys...
 * The About box is about.c's.
 */
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "ui.h"
#include "settings.h"
#include "dlgbuild.h"
#include "field.h"
#include "dialog.h"
#include "filepick.h"
#include "util.h"

/* ---------------- Settings ---------------- */

static char s_name[33], s_keep[3], s_gate[64], s_port[6];
static short s_clear, s_datesize, s_atstart, s_askover, s_sysfsel;

/* General (decided 8 Dec 2026): this Atari's name, the system file selector */
static void page_general(SETTINGS *s, short x, short y, void *user)
{
	(void)y;
	(void)user;
	set_text(s, x, set_y(s, 0), "This Atari's name:");
	set_field(s, x + SET_FX - 10, set_y(s, 0), s_name, 20, 'X');
	set_tick(s, x, set_y(s, 2), "Use the system file selector", &s_sysfsel);
}

/* Backup: the design's five */
static void page_backup(SETTINGS *s, short x, short y, void *user)
{
	(void)y;
	(void)user;
	set_text(s, x, set_y(s, 0), "Keep up to");
	set_field(s, x + 11, set_y(s, 0), s_keep, 2, '9');
	set_text(s, x + 15, set_y(s, 0), "versions");
	set_tick(s, x, set_y(s, 1), "Clear the archive bit", &s_clear);
	set_tick(s, x, set_y(s, 2), "Also compare date and size", &s_datesize);
	set_tick(s, x, set_y(s, 3), "Back up when EBackup starts", &s_atstart);
	set_tick(s, x, set_y(s, 4), "Ask before restoring over a file", &s_askover);
}

/* Gateway: the family's words (7.3), its address and port; no Direct connection (decided 8 Dec 2026) */
static void page_gateway(SETTINGS *s, short x, short y, void *user)
{
	(void)y;
	(void)user;
	set_text(s, x, set_y(s, 0), "Through the Gateway:");
	set_text(s, x + 2, set_y(s, 1), "Address:");
	set_field(s, x + SET_FX - 10, set_y(s, 1), s_gate, 20, 'X');
	set_text(s, x + 2, set_y(s, 2), "Port:");
	set_field(s, x + SET_FX, set_y(s, 2), s_port, 5, '9');
}

/* a number out of its limits says so (D30) */
static int settings_check(SETTINGS *s, void *user)
{
	long k = atol(s_keep), p = atol(s_port);
	(void)user;
	if (k < 1 || k > 99) {
		alert(1, "[1][Keep 1 to 99 versions.][ OK ]");
		set_show(s, 1);
		return 0;
	}
	if (p < 1 || p > 65535) {
		alert(1, "[1][The port is a number|from 1 to 65535.][ OK ]");
		set_show(s, 2);
		return 0;
	}
	return 1;
}

int dlg_settings(void)
{
	static const SET_PAGE pages[] = { { "General", page_general }, { "Backup", page_backup },
					  { "Gateway", page_gateway } };
	SET_DEF d;
	str_copy(s_name, opt.atari, sizeof(s_name));
	snprintf(s_keep, sizeof(s_keep), "%d", opt.keep);
	str_copy(s_gate, opt.gate, sizeof(s_gate));
	snprintf(s_port, sizeof(s_port), "%u", opt.gateport);
	s_clear = opt.clearbit;
	s_datesize = opt.datesize;
	s_atstart = opt.atstart;
	s_askover = opt.askover;
	s_sysfsel = opt.sysfsel;
	memset(&d, 0, sizeof(d));
	d.title = "Settings";
	d.pages = pages;
	d.npages = 3;
	d.height = 16;
	d.check = settings_check;
	if (!settings_dialog(&d))
		return 0;
	if (s_name[0])
		str_copy(opt.atari, s_name, sizeof(opt.atari));
	opt.keep = (short)atol(s_keep);
	str_copy(opt.gate, s_gate, sizeof(opt.gate));
	opt.gateport = (unsigned short)atol(s_port);
	opt.clearbit = s_clear;
	opt.datesize = s_datesize;
	opt.atstart = s_atstart;
	opt.askover = s_askover;
	opt.sysfsel = s_sysfsel;
	filepick_system = opt.sysfsel;
	return 1;
}

/* ---------------- a dialog opened once, its loop inside ----------------
 * dlg_modal draws the whole tree by the AES on TOS each time it is called: the Backup set dialog took an 8 MHz
 * ST 335 ms to open, and again at every click in its list. dlg_open draws it as Settings is drawn (the CPU's
 * where it can), dlg_do runs it, and only what changed is drawn again (dlg_draw) */

short run_open(OBJECT *t)
{
	short x, y, w, h;
	return dlg_open(t, &x, &y, &w, &h);
}

/* dlg_do, its exit without the double-click bit (as dlg_modal gives it) */
short run_do(OBJECT *t, short start, short cancel)
{
	short r = dlg_do(t, start, cancel);
	if (r != cancel || cancel >= 0)
		r &= 0x7fff;
	return r;
}

/* a button the loop goes on after: shown up again */
static void unpress(OBJECT *t, short o)
{
	t[o].ob_state &= ~SELECTED;
	dlg_draw(t, o);
}

/* ---------------- the Backup set dialog (the design's) ---------------- */

#define SW 46			/* the dialog's width, characters */
#define SROWS 5			/* folder rows shown */

static char f_name[32], f_leave[64], f_hh[3], f_mm[3], f_every[3], f_dest[FOLDERLEN];
static char f_rows[MAXFOLDER][FOLDERLEN];
static short f_n, f_sel = -1;
static char fp_dir[FP_PATH], fp_recent[FP_RECENT][FP_PATH];

int dlg_set(BSET *s, int is_new)
{
	DLGB b;
	OBJECT *t;
	short o_row[SROWS], o_add, o_remove, o_name, o_hand, o_daily, o_every, o_start, o_ok, o_cancel, i, r, y;
	short o_gate, o_dir, o_dest, o_pick;
	short when;
	(void)is_new;
	if (!db_alloc(&b, 72, 26, 0, 1, 0))
		return 0;
	str_copy(f_name, s->name, sizeof(f_name));
	str_copy(f_leave, s->leaveout, sizeof(f_leave));
	snprintf(f_hh, sizeof(f_hh), "%02d", s->at_h);
	snprintf(f_mm, sizeof(f_mm), "%02d", s->at_m);
	snprintf(f_every, sizeof(f_every), "%d", s->every);
	str_copy(f_dest, s->dest, sizeof(f_dest));
	for (f_n = 0; f_n < s->nfolder; f_n++)
		str_copy(f_rows[f_n], s->folder[f_n], FOLDERLEN);
	f_sel = -1;
	when = s->when;
	db_begin(&b, SW, 23);
	db_band(&b, SW, " Backup set");
	o_name = db_text(&b, 2, 2, "Name:");
	o_name = db_field(&b, 9, 2, f_name, 24, 'X');
	db_text(&b, 2, 4, "Folders:");
	db_add(&b, G_BOX, 0, 0, 0x00011100L, 2, 5, SW - 4, SROWS);
	for (i = 0; i < SROWS; i++)
		o_row[i] = db_add(&b, G_STRING, TOUCHEXIT, 0, (long)(i < f_n ? f_rows[i] : ""), 3, 5 + i, SW - 6, 1);
	o_add = db_button(&b, 2, 11, 14, "Add folder...", EXIT);
	o_remove = db_button(&b, 18, 11, 10, "Remove", EXIT);
	db_text(&b, 2, 13, "Leave out:");
	db_field(&b, 13, 13, f_leave, 30, 'X');
	/* where to (decided 9 Dec 2026): the Gateway, or a folder on a drive */
	/* the choices' 3D buttons a few pixels apart, as the family's settings put them (EFTP's): the AES draws
	   them larger than their cells, and in cells side by side or one under the other they ran into each
	   other and into the fields beside them on a colour screen (9 Dec 2026). PX: a cell and pixels after it */
#define PX(c, p) ((short)((c) | ((p) << 8)))
	db_text(&b, 2, 15, "Back up to:");
	o_gate = db_button(&b, 14, 15, 13, "the Gateway", SELECTABLE | TOUCHEXIT);
	o_dir = db_button(&b, 14, PX(16, 4), 13, "a folder", SELECTABLE | TOUCHEXIT);
	o_dest = db_framed(&b, db_long(&b, PX(28, 4), PX(16, 4), f_dest, 11, FOLDERLEN - 1, 0));
	o_pick = db_button(&b, PX(41, 6), PX(16, 4), 3, "...", EXIT);
	y = 18;
	o_hand = db_button(&b, 2, PX(y, 4), 10, "By hand", SELECTABLE | RBUTTON | TOUCHEXIT);
	o_daily = db_button(&b, PX(13, 4), PX(y, 4), 10, "Daily at", SELECTABLE | RBUTTON | TOUCHEXIT);
	db_field(&b, PX(24, 8), PX(y, 4), f_hh, 2, '9');
	db_text(&b, PX(27, 8), PX(y, 4), ":");
	db_field(&b, PX(28, 8), PX(y, 4), f_mm, 2, '9');
	o_every = db_button(&b, 2, PX(y + 1, 8), 10, "Every", SELECTABLE | RBUTTON | TOUCHEXIT);
	db_field(&b, PX(13, 4), PX(y + 1, 8), f_every, 2, '9');
	db_text(&b, PX(16, 4), PX(y + 1, 8), "hours");
	o_start = db_button(&b, PX(24, 8), PX(y + 1, 8), 10, "At start", SELECTABLE | RBUTTON | TOUCHEXIT);
#undef PX
	o_cancel = db_button(&b, SW - 24, (short)(21 | (8 << 8)), 10, "Cancel", SELECTABLE | EXIT);
	o_ok = db_button(&b, SW - 12, (short)(21 | (8 << 8)), 10, "OK", SELECTABLE | EXIT | DEFAULT);
	db_end(&b);
	t = b.tree;
	t[when == W_DAILY ? o_daily : when == W_EVERY ? o_every : when == W_START ? o_start : o_hand].ob_state |= SELECTED;
	t[f_dest[0] ? o_dir : o_gate].ob_state |= SELECTED;
	/* the pair is a choice: the 3D look of one (FL3DIND, as RBUTTON gives When's), not of a button that acts,
	   which showed no choice made on TOS 4 (9 Dec 2026); RBUTTON itself would join it to When's group */
	if (t[o_gate].ob_flags & 0x0600) {		/* (AES 3.4's FL3DMASK; FL3DIND 0x0200) */
		t[o_gate].ob_flags = (short)((t[o_gate].ob_flags & ~0x0600) | 0x0200);
		t[o_dir].ob_flags = (short)((t[o_dir].ob_flags & ~0x0600) | 0x0200);
	}
	dlg_name("Backup set");
	run_open(t);
	for (;;) {
		r = run_do(t, o_name, o_cancel);
		if (r < 0 || r == o_cancel)
			break;
		for (i = 0; i < SROWS; i++)
			if (r == o_row[i]) {
				f_sel = i < f_n ? i : -1;
				break;
			}
		if (i < SROWS) {
			short k;
			for (k = 0; k < SROWS; k++)
				if (t[o_row[k]].ob_state != (short)(k == f_sel ? SELECTED : 0)) {
					t[o_row[k]].ob_state = (short)(k == f_sel ? SELECTED : 0);
					dlg_draw(t, o_row[k]);
				}
			continue;
		}
		if (r == o_add) {
			static const FP_SPEC spec = { "Add folder", FP_CHOOSE_OK, "No folder added from yet", 0, 0, 0 };
			char path[FP_PATH];
			unpress(t, o_add);
			if (f_n >= MAXFOLDER) {
				alert(1, "[1][A set has up to 8 folders.][ OK ]");
				continue;
			}
			if (filepick_folder(&spec, fp_dir, fp_recent, path, sizeof(path), 0)) {
				size_t n = strlen(path);
				if (n > 3 && path[n - 1] == '\\')
					path[n - 1] = 0;		/* "C:\DOCS" as the design writes it; a root stays "C:\" */
				str_copy(f_rows[f_n], path, FOLDERLEN);
				if (f_n < SROWS) {
					t[o_row[f_n]].ob_spec = (long)f_rows[f_n];
					dlg_draw(t, o_row[f_n]);
				}
				f_n++;
			}
			continue;
		}
		if (r == o_remove) {
			unpress(t, o_remove);
			if (f_sel >= 0) {
				for (i = f_sel; i + 1 < f_n; i++)
					str_copy(f_rows[i], f_rows[i + 1], FOLDERLEN);
				f_n--;
				f_rows[f_n][0] = 0;
				t[o_row[f_sel]].ob_state = 0;
				for (i = f_sel; i < SROWS && i <= f_n; i++)
					dlg_draw(t, o_row[i]);
				f_sel = -1;
			}
			continue;
		}
		if (r == o_hand || r == o_daily || r == o_every || r == o_start)
			continue;
		if (r == o_gate || r == o_dir) {
			/* the two are one choice (their own, apart from When's) */
			t[o_gate].ob_state = (short)((t[o_gate].ob_state & ~SELECTED) | (r == o_gate ? SELECTED : 0));
			t[o_dir].ob_state = (short)((t[o_dir].ob_state & ~SELECTED) | (r == o_dir ? SELECTED : 0));
			dlg_draw(t, o_gate);
			dlg_draw(t, o_dir);
			continue;
		}
		if (r == o_pick) {
			static const FP_SPEC spec = { "Back up to", FP_CHOOSE_OK, "No folder backed up to yet", 0, 0, 0 };
			char path[FP_PATH];
			unpress(t, o_pick);
			if (filepick_folder(&spec, fp_dir, fp_recent, path, sizeof(path), 0)) {
				size_t n = strlen(path);
				if (n > 3 && path[n - 1] == '\\')
					path[n - 1] = 0;
				str_copy(f_dest, path, sizeof(f_dest));
				{
					/* the long field shows its new text from its end */
					LFIELD *lf = lf_of(t, o_dest);
					if (lf) {
						lf_end(lf);
						lf_view(lf);
					}
					dlg_draw(t, o_dest);
				}
				t[o_gate].ob_state &= ~SELECTED;
				t[o_dir].ob_state |= SELECTED;
				dlg_draw(t, o_gate);
				dlg_draw(t, o_dir);
			}
			continue;
		}
		if (r == o_ok) {
			long hh = atol(f_hh), mm = atol(f_mm), ev = atol(f_every);
			if (!f_name[0]) {
				alert(1, "[1][The set needs a name.][ OK ]");
				unpress(t, o_ok);
				continue;
			}
			if ((t[o_daily].ob_state & SELECTED) && (hh > 23 || mm > 59)) {
				alert(1, "[1][A time from 00:00 to 23:59.][ OK ]");
				unpress(t, o_ok);
				continue;
			}
			if ((t[o_dir].ob_state & SELECTED) &&
			    !(((f_dest[0] & ~0x20) >= 'A' && (f_dest[0] & ~0x20) <= 'Z') && f_dest[1] == ':')) {
				alert(1, "[1][Choose the folder to|back up to.][ OK ]");
				unpress(t, o_ok);
				continue;
			}
			if ((t[o_every].ob_state & SELECTED) && (ev < 1 || ev > 99)) {
				alert(1, "[1][Every 1 to 99 hours.][ OK ]");
				unpress(t, o_ok);
				continue;
			}
			str_copy(s->name, f_name, sizeof(s->name));
			str_copy(s->leaveout, f_leave, sizeof(s->leaveout));
			for (i = 0; i < f_n; i++)
				str_copy(s->folder[i], f_rows[i], FOLDERLEN);
			s->nfolder = f_n;
			s->when = (t[o_daily].ob_state & SELECTED) ? W_DAILY : (t[o_every].ob_state & SELECTED) ? W_EVERY :
				  (t[o_start].ob_state & SELECTED) ? W_START : W_HAND;
			s->at_h = (short)hh;
			s->at_m = (short)mm;
			s->every = (short)(ev ? ev : 4);
			if (t[o_dir].ob_state & SELECTED) {
				size_t n = strlen(f_dest);
				if (n > 3 && f_dest[n - 1] == '\\')
					f_dest[n - 1] = 0;
				str_copy(s->dest, f_dest, sizeof(s->dest));
			} else
				s->dest[0] = 0;
			dlg_close();
			db_free(&b);
			return 1;
		}
	}
	dlg_close();
	db_free(&b);
	return 0;
}

/* ---------------- Keys... ---------------- */

void dlg_shortcuts(void)
{
	/* the menu's keys (decided 8 Dec 2026), written by hand from it (3.2) */
	static const char *lines[] = {
		"^B  back up now            ^D  compare",
		"^R  restore                Undo, Esc  stop",
		"^N  new set                ^I  edit set",
		"Del delete set             ^A  select all",
		"Return, double-click: compare a set, open a folder",
		"Backspace  the folder up   Tab  the other pane",
		"Insert  the row's menu     F10 Hebrew keyboard",
		"^,  Settings               ^U, ^Q  quit",
		"Help  the user guide",
		"In dialogs: Tab, Space, the arrows reach every control"
	};
	DLGB b;
	short i, n = (short)(sizeof(lines) / sizeof(lines[0])), ok;
	const short W = 60;
	if (!db_alloc(&b, n + 4, 4, 0, 0, 0))
		return;
	db_begin(&b, W, n + 6);
	db_band(&b, W, " Keys");
	for (i = 0; i < n; i++)
		db_text(&b, 3, 3 + i, lines[i]);
	ok = db_button(&b, W - 12, n + 4, 10, "OK", SELECTABLE | EXIT | DEFAULT);
	db_end(&b);
	dlg_name("Keys");
	run_open(b.tree);
	run_do(b.tree, -1, ok);
	dlg_close();
	b.tree[ok].ob_state &= ~SELECTED;
	db_free(&b);
}
