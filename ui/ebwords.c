/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * ebwords.c - a backup's alerts (decided 8 and 9 Dec 2026), the same from
 * EBACKUP.PRG and from EBACKUP.ACC when it runs a backup the user asked for.
 */
#include <string.h>
#include <stdio.h>
#include "../src/store.h"
#include "../src/xfer.h"
#include "alert.h"
#include "util.h"
#include "ebwords.h"

const char *set_where(const BSET *s)
{
	static char w[32];
	long n;
	if (!s || !s->dest[0])
		return "the Gateway";
	n = (long)strlen(s->dest);
	/* an alert's line is 30 characters: a long folder's start and its end */
	if (n + 1 <= 26)
		snprintf(w, sizeof(w), "%s%s", s->dest, s->dest[n - 1] == '\\' ? "" : "\\");
	else
		snprintf(w, sizeof(w), "%.3s...%s\\", s->dest, s->dest + n - 18 + (s->dest[n - 1] == '\\'));
	return w;
}

void where_alert(const BSET *s)
{
	if (s && s->dest[0])
		alert(1, "[3][%s can't be reached:|is the disk in?][ OK ]", set_where(s));
	else
		alert(1, "[3][The Gateway doesn't answer:|is it on?][ OK ]");
}

void backup_alert(const BSET *s, int error, const char *why)
{
	switch (error) {
	case XE_GATE: where_alert(s); break;
	case XE_FULL:
		if (s->dest[0])
			alert(1, "[3][The disk %.2s is full.|The backup stopped; what|was sent is kept.][ OK ]", s->dest);
		else
			alert(1, "[3][The Gateway's disk is full.|The backup stopped; what|was sent is kept.][ OK ]");
		break;
	case XE_MEMORY: alert(1, "[3][Not enough memory for|this set's list of files.][ OK ]"); break;
	case XE_REFUSED:
	case XE_ANSWER:
		if (s->dest[0])
			alert(1, "[3][%s refused the|backup:|%s][ OK ]", set_where(s), why);
		else
			alert(1, "[3][The Gateway refused the|backup:|%s][ OK ]", why);
		break;
	}
}
