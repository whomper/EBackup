/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * ebwords.h - a backup's alerts, the program's and the accessory's (ebwords.c)
 */
#ifndef EBWORDS_H
#define EBWORDS_H

/* where a set's backups are, for an alert: "the Gateway", or its folder ("D:\BACKUP\", shortened to fit) */
const char *set_where(const BSET *s);
/* the alert when that place doesn't answer (the Gateway off, a drive gone) */
void where_alert(const BSET *s);
/* a backup that ended with the engine's XE_ error: its alert (XE_STOPPED none), why the place's own words */
void backup_alert(const BSET *s, int error, const char *why);
/* a backup's time in the log: its exchanges and its disk (who: the log's name for the program, "EBACKUP", or the accessory) */
void log_job_times(const char *who, const BACKUP *job);

/* "42 KB/s", the speed so far (EFTP's, ui/queue.c); "" before there is one */
void speed_str(unsigned long bytes, unsigned long ms, char *out, int size);

#endif
