/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * about.c - EBackup's About box: the AERA programs' shared one
 * (common/ui/aboutbox.c) with its tagline (decided 8 Dec 2026) and the
 * family's three status lines (common/ui/aboutline.c; the guidelines,
 * 1.3): the network and the Gateway, what EBackup has on the Gateway (the
 * info line's words), and the memory. EBackup's icon is the family's
 * (common/icons/EBACKUP.txt, decided 8 Dec 2026).
 */
#include <string.h>
#include <stdio.h>
#include "ui.h"
#include "aboutbox.h"
#include "aboutline.h"
#include "iconify.h"
#include "icon.h"
#include "icon16.h"
#include "icon256.h"
#include "../src/plat.h"

extern const char app_version[];

#define TAGLINE "Time travel for your files, on any Atari"

void dlg_about(void)
{
	static char net[80], sets_line[80], mem[80];
	ABOUT a = { "EBackup", app_version, TAGLINE, { net, sets_line, mem }, { 0, 0, 0 },
		    icon_bits, icon16_px, icon16_rgb, icon256_px, icon256_rgb };
	about_net_line(net, sizeof(net), net_stack(), opt.gate[0] ? ABOUT_GATEWAY : ABOUT_NO_GATEWAY,
		       running ? ABOUT_ONLINE : 0);
	job_about_line(sets_line, sizeof(sets_line));
	about_mem_line(mem, sizeof(mem));
	about_show(&a);
}

/* the iconified window: the icon, and under it how far the job running has got (common/ui/iconify.c) */
void icon_window(GRECT *area)
{
	static char shown[8] = "-";
	char s[8] = "";
	short pc = job_percent();
	if (pc >= 0)
		snprintf(s, sizeof(s), "%d%%", pc);
	if (!area && !strcmp(s, shown))
		return;
	strcpy(shown, s);
	icon_redraw(main_h, area, icon_bits, icon16_px, s);
}

/* the 256-colour icon's map made while EBackup is idle, at its first quiet turn: the About box opens faster */
void about_ready(void)
{
	ABOUT a = { "EBackup", app_version, TAGLINE, { 0, 0, 0 }, { 0, 0, 0 },
		    icon_bits, icon16_px, icon16_rgb, icon256_px, icon256_rgb };
	about_prepare(&a);
}
