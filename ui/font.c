/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * font.c - the text font of EBackup's window: the system font at the AES's
 * size. EBackup has no Font... (its menu bar, decided 8 Dec 2026), so this
 * is EFTP's ui/font.c without the Font dialog and the GDOS fonts: the cell
 * size, the font on a second workstation (the scroll's off-screen bitmap),
 * and the system font for dialogs, pop-ups and the About box. The system
 * font draws Hebrew at the Atari's places (HM_MAP).
 */
#include "ui.h"
#include "text.h"

short heb_mode = HM_MAP;
unsigned short heb_idx[27];

static void set_sys(short h)
{
	short w, hh;
	vst_font(h, 1);
	vst_height(h, gl_hchar >= 16 ? 13 : 6, &w, &hh);
	vst_alignment(h, 0, 5);
	if (h == vdi_h) {
		cw = w;
		ch = hh;
		text_font(vdi_h, 1, cw, ch);
	}
}

void font_apply(void)
{
	set_sys(vdi_h);
}

/* the window's font also on another workstation h, set once */
void font_on(short h)
{
	static short on_h;
	if (h == on_h)
		return;
	set_sys(h);
	on_h = h;
}

void font_reselect(void)
{
	short keep_cw = cw, keep_ch = ch;
	set_sys(vdi_h);
	cw = keep_cw;
	ch = keep_ch;
	text_font(vdi_h, 1, cw, ch);
}

/* the window's font is the system font: nothing to swap */
void font_sys_push(void)
{
}

void font_sys_pop(void)
{
}
