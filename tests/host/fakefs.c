/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * fakefs.c - fs_list (src/scan.h) over a table of files the tests set up:
 * the attributes, the archive bit above all, are the test's to say, as a
 * real FAT disk would have them. A folder is an entry with FA_DIR.
 */
#include <string.h>
#include "fakefs.h"

FAKEFILE fake_fs[FAKE_MAX];
int fake_n;
int fake_lists;			/* fs_list calls, for the tests' budgets */
const char *fake_unreadable;	/* a folder fs_list fails on */

void fake_clear(void)
{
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
