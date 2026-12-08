/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * fs_tos.c - scan.h's machine layer on GEMDOS. fs_list is common's dir_read
 * (atari/dirread.c): a folder read whole, on MiNT with its long names,
 * elsewhere with Fsfirst/Fsnext in a DTA of its own; hidden and system
 * files included (a backup takes them), links left out. One look per file
 * (guidelines 6.5): the sizes, dates and attributes come from the listing.
 */
#include <string.h>
#include "tos.h"
#include "scan.h"
#include "dirread.h"

static DTA dta;			/* fs_stat's and fs_clear_archive's */

/* dir_read's entry as the walk's */
typedef struct {
	int (*fn)(void *u, const FSENT *e);
	void *u;
} TO_SCAN;

static int to_scan(void *u, const DR_ENT *d)
{
	TO_SCAN *t = u;
	FSENT e;
	e.name = d->name;
	e.size = d->size;
	e.date = d->date;
	e.time = d->time;
	e.attr = d->attr;
	return t->fn(t->u, &e);
}

int fs_list(const char *dir, int (*fn)(void *u, const FSENT *e), void *u)
{
	TO_SCAN t;
	t.fn = fn;
	t.u = u;
	/* every file, hidden and system ones too; MiNT's long names; links left out (a link to a folder above
	   would lead the walk round for ever) */
	return dir_read(dir, DR_NOLINKS, to_scan, &t) < 0 ? -1 : 0;
}

long fs_read(const char *path, long off, void *buf, long n)
{
	long h = Fopen(path, 0), r;
	if (h < 0)
		return h;
	r = off ? Fseek(off, (short)h, 0) : 0;
	if (r >= 0)
		r = Fread((short)h, n, buf);
	Fclose((short)h);
	return r;
}

int fs_stat(const char *path, FSENT *e)
{
	void *old = Fgetdta();
	long r;
	Fsetdta(&dta);
	r = Fsfirst(path, FA_RDONLY | FA_HIDDEN | FA_SYSTEM);
	Fsetdta(old);
	if (r < 0)
		return (int)r;
	e->name = 0;
	e->size = (long)dta.d_length;
	e->date = dta.d_date;
	e->time = dta.d_time;
	e->attr = dta.d_attrib;
	return 0;
}

int fs_clear_archive(const char *path, long size, unsigned short date, unsigned short time)
{
	void *old = Fgetdta();
	long r, a;
	Fsetdta(&dta);
	r = Fsfirst(path, FA_RDONLY | FA_HIDDEN | FA_SYSTEM);
	Fsetdta(old);
	if (r < 0)
		return (int)r;
	if ((long)dta.d_length != size || dta.d_date != date || dta.d_time != time)
		return 0;
	if (!(dta.d_attrib & FA_ARCH))
		return 1;
	a = Fattrib(path, 1, dta.d_attrib & (FA_RDONLY | FA_HIDDEN | FA_SYSTEM));
	return a < 0 ? (int)a : 1;
}
