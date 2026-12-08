/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * main.c - EBackup's program: the GEM side of phase 1 grows here (the
 * window, the backup sets, Compare, Restore, Settings), on the engine in
 * src/. common/atari/cpucheck.c's main() comes first and calls app_main().
 */
#include "tos.h"
#include "gem.h"

/* cpucheck.c: every 68000 passes; the FireBee is sent to its own package
   (guidelines 7.4) */
#ifdef __mcoldfire__
const long cpu_need = 0;
const char cpu_alert[] = "[3][EBACKUP.PRG is for the FireBee.|On an ST, a TT or a Falcon,|install EBackup's standard|package.][ Quit ]";
#else
const long cpu_need = 0;
const char cpu_alert[] = "";
const char cpu_cf_alert[] = "[3][EBACKUP.PRG is for the ST, TT|and Falcon. On the FireBee,|install EBackup's FireBee|package.][ Quit ]";
#endif

int app_main(void)
{
	if (appl_init() < 0)
		return 1;
	appl_exit();
	return 0;
}
