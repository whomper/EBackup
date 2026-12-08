/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * fs_tos.c - fs_list (src/scan.h) on GEMDOS: a folder's entries read whole
 * with Fsfirst/Fsnext in the engine's own DTA (the one before put back
 * after), hidden and system files included (a backup takes them), "." and
 * ".." and the volume label left out. One look per file (guidelines 6.5):
 * the sizes, dates and attributes come from the DTA, nothing is opened.
 *
 * To come (asked of the hub, 8 Dec 2026): on MiNT the folder read with
 * Dopendir and Dxreaddir, as common's filepick.c does, so a long name on
 * an ext2 or VFAT drive is not left out.
 */
#include <string.h>
#include "tos.h"
#include "scan.h"

static DTA dta;

int fs_list(const char *dir, int (*fn)(void *u, const FSENT *e), void *u)
{
	char mask[520];
	void *old = Fgetdta();
	long n = (long)strlen(dir), r;
	if (n + 5 > (long)sizeof(mask))
		return -1;
	memcpy(mask, dir, n);
	if (n && mask[n - 1] != '\\')
		mask[n++] = '\\';
	strcpy(mask + n, "*.*");
	Fsetdta(&dta);
	for (r = Fsfirst(mask, FA_RDONLY | FA_HIDDEN | FA_SYSTEM | FA_DIR); r == 0; r = Fsnext()) {
		FSENT e;
		if (dta.d_attrib & FA_VOLUME)
			continue;
		if (dta.d_fname[0] == '.' && (!dta.d_fname[1] || (dta.d_fname[1] == '.' && !dta.d_fname[2])))
			continue;
		e.name = dta.d_fname;
		e.size = (long)dta.d_length;
		e.date = dta.d_date;
		e.time = dta.d_time;
		e.attr = dta.d_attrib;
		if (fn(u, &e))
			break;
	}
	Fsetdta(old);
	/* -33 (no file) and -49 (no more) are an empty folder's or the end */
	return (r == 0 || r == -33 || r == -49) ? 0 : -1;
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
