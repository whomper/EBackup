/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * sched.h - when a backup set is due (phase 2's schedule, decided 8 Dec 2026:
 * by hand, daily at a time, every N hours, at start), from the clock and the
 * set's last backup. Times are minutes from 1 Jan 2000 (a long holds them past
 * the year 4000), worked out a few times a minute at most. No GEM here: built
 * for this computer too (tests/host/unit.c).
 */
#ifndef EB_SCHED_H
#define EB_SCHED_H

#include "plat.h"
#include "store.h"

/* the clock's time as minutes from 1 Jan 2000 (0: before it, or no clock) */
long sched_minutes(const PFTIME *t);
/* and back */
void sched_time(long minutes, PFTIME *t);

/* "2026-12-09 18:00" <-> minutes (0: none, or not a time) */
long sched_parse(const char *s);
void sched_text(long minutes, char *out, int size);

/* the set is due now: daily, its time has come since its last backup (the
   last time of day passed, today's or yesterday's); every N hours, N hours
   since the last (or never backed up); at start, not yet this boot
   (started: it ran since the machine started); by hand, never */
int sched_due(const BSET *s, long now, int started);

/* when it is due next, minutes (0: never on its own: by hand, or at start once
   it ran); a set due now gives now */
long sched_next(const BSET *s, long now, int started);

#endif
