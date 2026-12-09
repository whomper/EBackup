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

long fs_write(const char *path, long off, const void *buf, long n)
{
	long h = off ? Fopen(path, 1) : Fcreate(path, 0), r;
	if (h < 0)
		return h;
	r = off ? Fseek(off, (short)h, 0) : 0;
	if (r >= 0)
		r = n ? Fwrite((short)h, n, buf) : 0;
	Fclose((short)h);
	return r;
}

long fs_write_dated(const char *path, long off, const void *buf, long n, unsigned short date, unsigned short time)
{
	long h = off ? Fopen(path, 1) : Fcreate(path, 0), r;
	unsigned short dt[2];
	if (h < 0)
		return h;
	r = off ? Fseek(off, (short)h, 0) : 0;
	if (r >= 0)
		r = n ? Fwrite((short)h, n, buf) : 0;
	dt[0] = time;
	dt[1] = date;
	Fdatime(dt, (short)h, 1);
	Fclose((short)h);
	return r;
}

int fs_mkdirs(const char *file)
{
	char p[520];
	long n = (long)strlen(file), i;
	if (n >= (long)sizeof(p))
		return -64;
	memcpy(p, file, n + 1);
	/* each folder after the drive's root ("C:\"), made where Dcreate finds it missing */
	for (i = 3; i < n; i++)
		if (p[i] == '\\') {
			long r;
			p[i] = 0;
			r = Dcreate(p);
			p[i] = '\\';
			if (r < 0 && r != -36)		/* -36: it is there already */
				return (int)r;
		}
	return 0;
}

int fs_replace(const char *tmp, const char *dest)
{
	long r;
	Fdelete(dest);
	r = Frename(tmp, dest);
	return r < 0 ? (int)r : 0;
}

int fs_settime(const char *path, unsigned short date, unsigned short time)
{
	unsigned short dt[2];
	long h = Fopen(path, 0);
	if (h < 0)
		return (int)h;
	dt[0] = time;
	dt[1] = date;
	Fdatime(dt, (short)h, 1);
	Fclose((short)h);
	return 0;
}

int fs_setattr(const char *path, unsigned char attr)
{
	long r = Fattrib(path, 1, attr & (FA_RDONLY | FA_HIDDEN | FA_SYSTEM));
	return r < 0 ? (int)r : 0;
}

int fs_remove(const char *path)
{
	long r = Fdelete(path);
	return r < 0 ? (int)r : 0;
}

int fs_rename(const char *from, const char *to)
{
	long r = Frename(from, to);
	return r < 0 ? (int)r : 0;
}

int fs_mkdir(const char *dir)
{
	long r = Dcreate(dir);
	return r < 0 ? (int)r : 0;
}

int fs_rmdir(const char *dir)
{
	long r = Ddelete(dir);
	return r < 0 ? (int)r : 0;
}

static int stop_one(void *u, const DR_ENT *d)
{
	(void)u;
	(void)d;
	return 1;
}

int fs_isdir(const char *path)
{
	void *old;
	long r, n = (long)strlen(path);
	char root[4];
	/* a drive's root has no entry of its own: its being there is Drvmap's and a listing that works */
	if (n == 2 || (n == 3 && path[2] == '\\')) {
		int d = (path[0] & ~0x20) - 'A';
		if (d < 0 || d > 31 || !((Drvmap() >> d) & 1))
			return 0;
		root[0] = path[0];
		root[1] = ':';
		root[2] = '\\';
		root[3] = 0;
		return dir_read(root, DR_NOLINKS, stop_one, 0) >= 0;
	}
	old = Fgetdta();
	Fsetdta(&dta);
	r = Fsfirst(path, FA_DIR | FA_RDONLY | FA_HIDDEN | FA_SYSTEM);
	Fsetdta(old);
	return r >= 0 && (dta.d_attrib & FA_DIR);
}
