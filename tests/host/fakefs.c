/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * fakefs.c - fs_list (src/scan.h) over a table of files the tests set up:
 * the attributes, the archive bit above all, are the test's to say, as a
 * real FAT disk would have them. A folder is an entry with FA_DIR.
 */
#define _POSIX_C_SOURCE 199309L
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "fakefs.h"

FAKEFILE fake_fs[FAKE_MAX];
int fake_n;
int fake_lists;			/* fs_list calls, for the tests' budgets */
const char *fake_unreadable;	/* a folder fs_list fails on */

void fake_clear(void)
{
	int i;
	for (i = 0; i < fake_n; i++)
		free(fake_fs[i].data);
	fake_n = 0;
	fake_lists = 0;
	fake_unreadable = 0;
}

void fake_add(const char *path, long size, unsigned short date, unsigned short time, unsigned char attr)
{
	FAKEFILE *f = &fake_fs[fake_n++];
	strncpy(f->path, path, sizeof(f->path) - 1);
	f->path[sizeof(f->path) - 1] = 0;
	f->size = size;
	f->date = date;
	f->time = time;
	f->attr = attr;
	f->data = 0;
}

FAKEFILE *fake_find(const char *path)
{
	int i;
	for (i = 0; i < fake_n; i++)
		if (!strcmp(fake_fs[i].path, path))
			return &fake_fs[i];
	return 0;
}

int fs_list(const char *dir, int (*fn)(void *u, const FSENT *e), void *u)
{
	size_t n = strlen(dir);
	int i, any = 0;
	fake_lists++;
	if (fake_unreadable && !strcmp(dir, fake_unreadable))
		return -1;
	if (n && dir[n - 1] == '\\')
		n--;
	for (i = 0; i < fake_n; i++) {
		const char *p = fake_fs[i].path;
		FSENT e;
		if (strncmp(p, dir, n) || p[n] != '\\' || strchr(p + n + 1, '\\'))
			continue;
		any = 1;
		e.name = p + n + 1;
		e.size = fake_fs[i].size;
		e.date = fake_fs[i].date;
		e.time = fake_fs[i].time;
		e.attr = fake_fs[i].attr;
		if (fn(u, &e))
			break;
	}
	(void)any;
	return 0;
}

/* a fake file's bytes: made from its path and place, the same every time */
unsigned char fake_byte(const FAKEFILE *f, long at)
{
	return (unsigned char)(at * 7 + (unsigned char)f->path[at % strlen(f->path)]);
}

/* a file that changes under the reader: at its fake_change_at-th read its time moves on (every read after
   it too when fake_change_every) */
const char *fake_change_path;
int fake_change_at, fake_change_every, fake_reads, fake_bit_clears;
int fake_read_ms, fake_read_us_kb;

/* the host's files are opened afresh each time: keeping one open is the Atari's (atari/fs_tos.c) */
int fs_keep_open;

void fs_close_all(void)
{
}

long fs_read(const char *path, long off, void *buf, long n)
{
	FAKEFILE *f = fake_find(path);
	long i;
	if (f && fake_change_path && !strcmp(path, fake_change_path) &&
	    (++fake_reads == fake_change_at || (fake_change_every && fake_reads > fake_change_at)))
		f->time++;
	if (!f || (f->attr & FA_DIR))
		return -33;
	if (off >= f->size)
		return 0;
	if (n > f->size - off)
		n = f->size - off;
	for (i = 0; i < n; i++)
		((unsigned char *)buf)[i] = fake_at(f, off + i);
	if (fake_read_ms) {
		long us = fake_read_ms * 1000L + (n >> 10) * fake_read_us_kb;
		struct timespec ts;
		ts.tv_sec = us / 1000000;
		ts.tv_nsec = (us % 1000000) * 1000;
		nanosleep(&ts, 0);
	}
	return n;
}

int fs_stat(const char *path, FSENT *e)
{
	FAKEFILE *f = fake_find(path);
	if (!f)
		return -33;
	e->name = 0;
	e->size = f->size;
	e->date = f->date;
	e->time = f->time;
	e->attr = f->attr;
	return 0;
}

int fs_clear_archive(const char *path, long size, unsigned short date, unsigned short time, int attr)
{
	FAKEFILE *f = fake_find(path);
	if (!f)
		return -33;
	fake_bit_clears++;
	if (attr < 0 && (f->size != size || f->date != date || f->time != time))
		return 0;
	f->attr &= ~FA_ARCH;
	return 1;
}

unsigned char fake_at(const FAKEFILE *f, long at)
{
	return f->data ? f->data[at] : fake_byte(f, at);
}

long fs_write(const char *path, long off, const void *buf, long n)
{
	FAKEFILE *f = fake_find(path);
	unsigned char *d;
	if (!off) {
		if (!f) {
			fake_add(path, 0, 0, 0, FA_ARCH);
			f = fake_find(path);
		}
		free(f->data);
		f->data = 0;
		f->size = 0;
		f->attr |= FA_ARCH;
	}
	if (!f || off != f->size)
		return -36;
	if (!(d = realloc(f->data, off + n + 1)))
		return -39;
	if (!f->data && off)
		return -36;
	memcpy(d + off, buf, n);
	f->data = d;
	f->size = off + n;
	return n;
}

int fs_mkdirs(const char *file)
{
	char p[256];
	size_t i, n = strlen(file);
	if (n >= sizeof(p))
		return -64;
	memcpy(p, file, n + 1);
	for (i = 3; i < n; i++)
		if (p[i] == '\\') {
			p[i] = 0;
			if (!fake_find(p))
				fake_add(p, 0, 0, 0, FA_DIR);
			p[i] = '\\';
		}
	return 0;
}

int fs_remove(const char *path)
{
	FAKEFILE *f = fake_find(path);
	if (!f)
		return -33;
	free(f->data);
	*f = fake_fs[--fake_n];
	return 0;
}

int fs_replace(const char *tmp, const char *dest)
{
	FAKEFILE *f;
	fs_remove(dest);
	f = fake_find(tmp);
	if (!f)
		return -33;
	strncpy(f->path, dest, sizeof(f->path) - 1);
	f->path[sizeof(f->path) - 1] = 0;
	return 0;
}

int fs_settime(const char *path, unsigned short date, unsigned short time)
{
	FAKEFILE *f = fake_find(path);
	if (!f)
		return -33;
	f->date = date;
	f->time = time;
	return 0;
}

int fs_setattr(const char *path, unsigned char attr)
{
	FAKEFILE *f = fake_find(path);
	if (!f)
		return -33;
	f->attr = attr & (FA_RDONLY | FA_HIDDEN | FA_SYSTEM);
	return 0;
}

int fs_rename(const char *from, const char *to)
{
	FAKEFILE *f = fake_find(from);
	if (!f || fake_find(to))
		return -36;
	strncpy(f->path, to, sizeof(f->path) - 1);
	f->path[sizeof(f->path) - 1] = 0;
	return 0;
}

int fs_mkdir(const char *dir)
{
	char parent[256];
	const char *bs = strrchr(dir, '\\');
	size_t n = bs ? (size_t)(bs - dir) : 0;
	if (fake_find(dir))
		return -36;
	if (n > 2 && n < sizeof(parent)) {
		memcpy(parent, dir, n);
		parent[n] = 0;
		if (!fake_find(parent))
			return -34;
	}
	fake_add(dir, 0, 0, 0, FA_DIR);
	return 0;
}

int fs_rmdir(const char *dir)
{
	FAKEFILE *f = fake_find(dir);
	size_t n = strlen(dir);
	int i;
	if (!f || !(f->attr & FA_DIR))
		return -34;
	for (i = 0; i < fake_n; i++)
		if (!strncmp(fake_fs[i].path, dir, n) && fake_fs[i].path[n] == '\\')
			return -36;		/* not empty */
	return fs_remove(dir);
}

int fs_isdir(const char *path)
{
	FAKEFILE *f;
	size_t n = strlen(path);
	int i;
	if (n == 2 || (n == 3 && path[2] == '\\')) {	/* a drive: there when something is on it */
		for (i = 0; i < fake_n; i++)
			if (!strncmp(fake_fs[i].path, path, 2))
				return 1;
		return 0;
	}
	f = fake_find(path);
	return f && (f->attr & FA_DIR);
}

long fs_write_dated(const char *path, long off, const void *buf, long n, unsigned short date, unsigned short time)
{
	long r = fs_write(path, off, buf, n);
	if (r >= 0)
		fs_settime(path, date, time);
	return r;
}
