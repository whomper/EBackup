/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * ebtwin.h - EBACKUP.PRG and EBACKUP.ACC side by side where the system
 * multitasks (MagiC, MiNT with XaAES or N.AES): the accessory runs the
 * backups, the program hands it the work rather than holding its window
 * (decided 8 Dec 2026). Three messages between the twins alone, as twin.c's
 * TWIN_ASK and TWIN_HERE (the guidelines' 4.1 is about apps handing each
 * other work): each side sends them only to the twin it found (the
 * accessory appl_search lists as EBACKUP, the AES's name for both, or the
 * program twin.c found) and takes them only from it (msg[1]). No
 * pointers: everything in msg[3..7].
 *
 *   EB_RUN    PRG -> ACC  back up the set msg[3] (its place in
 *                         EBACKUP.INF's list, the first 0). The ACC
 *                         reads EBACKUP.INF again first; busy with
 *                         another, it answers with that one's EB_STATE
 *   EB_STATE  ACC -> PRG  the backup the ACC runs, every second and at
 *                         its end: msg[3] the set's place << 8 | EBS_*;
 *                         EBS_RUN msg[4] the per-mille sent; at the end
 *                         msg[4..5] the files sent, msg[6..7] the KB
 *                         (high word first); EBS_FAILED msg[4] the
 *                         engine's XE_ error. The ACC wrote LAST= when it
 *                         was done; the program takes it from EBS_DONE
 *   EB_STOP   PRG -> ACC  stop the backup (what was sent is kept)
 *
 * No EB_STATE for 5 s, or the ACC gone, and the program takes the job back:
 * the set stays due, so the schedule tries again. The program quitting
 * mid-backup leaves the ACC to carry on.
 * (0x4543 is not used: EContact's retired EC_OPEN, which an old EContact
 * could still send.)
 */
#ifndef EBTWIN_H
#define EBTWIN_H

#define EB_RUN		0x4542
#define EB_STATE	0x4544
#define EB_STOP		0x4546

#define EBS_RUN		1
#define EBS_DONE	2
#define EBS_STOPPED	3
#define EBS_FAILED	4

#define EB_HEARD_MS	5000UL		/* no EB_STATE for this long: the ACC is taken for gone */
#define EB_STATE_MS	1000UL		/* the ACC's EB_STATE while it runs */

/* the system runs programs side by side: MagiC, or MiNT with an AES 4 (XaAES, N.AES) */
static inline int eb_parallel(void)
{
	return get_cookie(0x4D616758L) != 0 ||				/* MagX */
	       (get_cookie(0x4D694E54L) != 0 && aes_version() >= 0x0400);	/* MiNT */
}

#endif
