/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * sched.c - when a backup set is due (sched.h).
 */
#include <string.h>
#include "sched.h"
#include "util.h"

static int leap(int y)
{
	return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
}

static const short mdays[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };

/* days from 1 Jan 2000 to the start of year y (y >= 2000) */
static long year_days(int y)
{
	long d = 0;
	int k;
	for (k = 2000; k < y; k++)
		d += leap(k) ? 366 : 365;
	return d;
}

long sched_minutes(const PFTIME *t)
{
	long d;
	int m;
	if (!t || t->year < 2000 || t->year > 2199 || t->mon < 1 || t->mon > 12 || t->day < 1 || t->day > 31)
		return 0;
	d = year_days(t->year);
	for (m = 1; m < t->mon; m++)
		d += mdays[m - 1] + (m == 2 && leap(t->year));
	d += t->day - 1;
	return d * 1440L + t->hour * 60L + t->min;
}

void sched_time(long minutes, PFTIME *t)
{
	long d = minutes / 1440L, r = minutes % 1440L;
	int y = 2000, m = 1;
	memset(t, 0, sizeof(*t));
	if (minutes < 0)
		return;
	while (d >= (leap(y) ? 366 : 365)) {
		d -= leap(y) ? 366 : 365;
		y++;
	}
	while (m < 12 && d >= mdays[m - 1] + (m == 2 && leap(y))) {
		d -= mdays[m - 1] + (m == 2 && leap(y));
		m++;
	}
	t->year = (short)y;
	t->mon = (short)m;
	t->day = (short)(d + 1);
	t->hour = (short)(r / 60);
	t->min = (short)(r % 60);
}

static long digits_n(const char **p, int n)
{
	long v = 0;
	int k;
	for (k = 0; k < n; k++, (*p)++) {
		if (**p < '0' || **p > '9')
			return -1;
		v = v * 10 + (**p - '0');
	}
	return v;
}

long sched_parse(const char *s)
{
	PFTIME t;
	long y, mo, d, h, mi;
	if (!s || strlen(s) < 16)
		return 0;
	y = digits_n(&s, 4);
	if (*s++ != '-' || (mo = digits_n(&s, 2)) < 0 || *s++ != '-' || (d = digits_n(&s, 2)) < 0 || *s++ != ' ' ||
	    (h = digits_n(&s, 2)) < 0 || *s++ != ':' || (mi = digits_n(&s, 2)) < 0 || y < 0 || h > 23 || mi > 59)
		return 0;
	t.year = (short)y;
	t.mon = (short)mo;
	t.day = (short)d;
	t.hour = (short)h;
	t.min = (short)mi;
	t.sec = 0;
	return sched_minutes(&t);
}

void sched_text(long minutes, char *out, int size)
{
	PFTIME t;
	char b[20];
	if (minutes <= 0) {
		if (size > 0)
			out[0] = 0;
		return;
	}
	sched_time(minutes, &t);
	b[0] = (char)('0' + t.year / 1000 % 10);
	b[1] = (char)('0' + t.year / 100 % 10);
	b[2] = (char)('0' + t.year / 10 % 10);
	b[3] = (char)('0' + t.year % 10);
	b[4] = '-';
	b[5] = (char)('0' + t.mon / 10);
	b[6] = (char)('0' + t.mon % 10);
	b[7] = '-';
	b[8] = (char)('0' + t.day / 10);
	b[9] = (char)('0' + t.day % 10);
	b[10] = ' ';
	b[11] = (char)('0' + t.hour / 10);
	b[12] = (char)('0' + t.hour % 10);
	b[13] = ':';
	b[14] = (char)('0' + t.min / 10);
	b[15] = (char)('0' + t.min % 10);
	b[16] = 0;
	str_copy(out, b, size);
}

/* a daily set's time of day last passed at or before now */
static long daily_last(const BSET *s, long now)
{
	long slot = now - now % 1440L + s->at_h * 60L + s->at_m;
	return slot <= now ? slot : slot - 1440L;
}

int sched_due(const BSET *s, long now, int started)
{
	if (!s || now <= 0 || s->nfolder <= 0)
		return 0;
	switch (s->when) {
	case W_DAILY:
		return s->last < daily_last(s, now);
	case W_EVERY:
		return !s->last || now - s->last >= s->every * 60L;
	case W_START:
		return !started;
	}
	return 0;
}

long sched_next(const BSET *s, long now, int started)
{
	if (!s || now <= 0 || s->nfolder <= 0)
		return 0;
	if (sched_due(s, now, started))
		return now;
	switch (s->when) {
	case W_DAILY:
		return daily_last(s, now) + 1440L;
	case W_EVERY:
		return s->last + s->every * 60L;
	}
	return 0;
}
