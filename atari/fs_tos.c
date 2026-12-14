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

/* a file kept open from one read (or write) to the next where fs_keep_open allows it: an Fseek far into a big
   file follows its clusters from the start, so a read that opened the file each time cost more the further in
   it was (a 6 MB file from an emulated Falcon's IDE disk: 202 s, 28 s kept open; 10 Dec 2026). One for
   reading, one for writing; each closed before anything else is done to its file */
int fs_keep_open;

typedef struct {
	short h;		/* -1: none */
	long pos;
	char path[260];
} KEPT;

static KEPT kr = { -1, 0, "" }, kw = { -1, 0, "" };

static void kept_close(KEPT *k)
{
	if (k->h >= 0)
		Fclose(k->h);
	k->h = -1;
}

void fs_close_all(void)
{
	kept_close(&kr);
	kept_close(&kw);
}

/* the handle kept for path at off, or -1 (any other kept in k closed) */
static short kept_at(KEPT *k, const char *path, long off)
{
	if (k->h >= 0 && k->pos == off && !strcmp(k->path, path))
		return k->h;
	kept_close(k);
	return -1;
}

static void kept_keep(KEPT *k, const char *path, long h, long pos)
{
	if (fs_keep_open && strlen(path) < sizeof(k->path)) {
		strcpy(k->path, path);
		k->h = (short)h;
		k->pos = pos;
	} else
		Fclose((short)h);
}

long fs_read(const char *path, long off, void *buf, long n)
{
	long h, r;
	if (kw.h >= 0 && !strcmp(kw.path, path))
		kept_close(&kw);	/* what was written, on the disk before it is read */
	if ((h = kept_at(&kr, path, off)) >= 0) {
		kr.h = -1;
	} else {
		if ((h = Fopen(path, 0)) < 0)
			return h;
		if (off && (r = Fseek(off, (short)h, 0)) < 0) {
			Fclose((short)h);
			return r;
		}
	}
	r = Fread((short)h, n, buf);
	if (r < 0) {
		Fclose((short)h);
		return r;
	}
	kept_keep(&kr, path, h, off + r);
	return r;
}

int fs_stat(const char *path, FSENT *e)
{
	void *old = Fgetdta();
	long r;
	if (kw.h >= 0 && !strcmp(kw.path, path))
		kept_close(&kw);	/* its size and date as written: an open file's listing has its old ones */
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

int fs_clear_archive(const char *path, long size, unsigned short date, unsigned short time, int attr)
{
	void *old = Fgetdta();
	long r, a;
	/* its own kept handles closed, the next file's (opened early) left open */
	if (kr.h >= 0 && !strcmp(kr.path, path))
		kept_close(&kr);
	if (kw.h >= 0 && !strcmp(kw.path, path))
		kept_close(&kw);
	if (attr >= 0) {
		if (!(attr & FA_ARCH))
			return 1;
		a = Fattrib(path, 1, attr & (FA_RDONLY | FA_HIDDEN | FA_SYSTEM));
		return a < 0 ? (int)a : 1;
	}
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

/* path opened for writing at off (made anew at 0), the kept handle when it is there: the handle, < 0 an error */
static long w_open(const char *path, long off)
{
	long h, r;
	if (kr.h >= 0 && !strcmp(kr.path, path))
		kept_close(&kr);
	if (off && (h = kept_at(&kw, path, off)) >= 0) {
		kw.h = -1;
		return h;
	}
	kept_close(&kw);
	if ((h = off ? Fopen(path, 1) : Fcreate(path, 0)) < 0)
		return h;
	if (off && (r = Fseek(off, (short)h, 0)) < 0) {
		Fclose((short)h);
		return r;
	}
	return h;
}

long fs_write(const char *path, long off, const void *buf, long n)
{
	long h = w_open(path, off), r;
	if (h < 0)
		return h;
	r = n ? Fwrite((short)h, n, buf) : 0;
	if (r < 0 || r != n) {
		Fclose((short)h);
		return r;
	}
	kept_keep(&kw, path, h, off + r);
	return r;
}

long fs_write_dated(const char *path, long off, const void *buf, long n, unsigned short date, unsigned short time)
{
	long h = w_open(path, off), r;
	unsigned short dt[2];
	if (h < 0)
		return h;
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
	fs_close_all();
	Fdelete(dest);
	r = Frename(tmp, dest);
	return r < 0 ? (int)r : 0;
}

int fs_settime(const char *path, unsigned short date, unsigned short time)
{
	unsigned short dt[2];
	long h;
	fs_close_all();
	if ((h = Fopen(path, 0)) < 0)
		return (int)h;
	dt[0] = time;
	dt[1] = date;
	Fdatime(dt, (short)h, 1);
	Fclose((short)h);
	return 0;
}

int fs_setattr(const char *path, unsigned char attr)
{
	long r;
	fs_close_all();
	r = Fattrib(path, 1, attr & (FA_RDONLY | FA_HIDDEN | FA_SYSTEM));
	return r < 0 ? (int)r : 0;
}

int fs_remove(const char *path)
{
	long r;
	fs_close_all();
	r = Fdelete(path);
	return r < 0 ? (int)r : 0;
}

int fs_rename(const char *from, const char *to)
{
	long r;
	fs_close_all();
	r = Frename(from, to);
	return r < 0 ? (int)r : 0;
}

int fs_mkdir(const char *dir)
{
	long r = Dcreate(dir);
	return r < 0 ? (int)r : 0;
}

int fs_rmdir(const char *dir)
{
	long r;
	fs_close_all();
	r = Ddelete(dir);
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
