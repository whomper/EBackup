/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * scan.c - a backup set walked a folder a step (scan.h).
 */
#include <stdlib.h>
#include <string.h>
#include "scan.h"
#include "dirlist.h"
#include "util.h"

#define PATH_MAX_EB 512
#define POOL_BLOCK 8192L

/* a copy of path in the scan's blocks; 0 when memory ran out */
static char *pool_dup(SCAN *s, const char *path)
{
	long n = (long)strlen(path) + 1;
	char *r;
	if (n > s->left) {
		long size = n + (long)sizeof(void *) > POOL_BLOCK ? n + (long)sizeof(void *) : POOL_BLOCK;
		void **b = malloc(size);
		if (!b)
			return 0;
		*b = s->pool;
		s->pool = b;
		s->at = (char *)(b + 1);
		s->left = size - (long)sizeof(void *);
	}
	r = s->at;
	memcpy(r, path, n);
	s->at += n;
	s->left -= n;
	return r;
}

/* the mark of a file found, against its entry in the last version */
int scan_mark(const SCANSET *set, const MENT *m, const FSENT *e)
{
	if (!m)
		return SM_NEW;
	/* with "Also compare date and size", a file as the Gateway has it (its size, date and time) is Same, its archive
	   bit or not: an identical file is never marked anything else (decided 14 Dec 2026); without it the bit alone
	   tells */
	if (set->datesize)
		return m->size != e->size || m->date != e->date || m->time != e->time ? SM_CHANGED : SM_SAME;
	return e->attr & FA_ARCH ? SM_CHANGED : SM_SAME;
}

static int left_out(const char *leaveout, const char *name)
{
	char mask[64];
	const char *p = leaveout;
	if (!p)
		return 0;
	while (*p) {
		int n = 0;
		while (*p == ' ' || *p == ',')
			p++;
		while (*p && *p != ' ' && *p != ',')
			if (n < (int)sizeof(mask) - 1)
				mask[n++] = *p++;
			else
				p++;
		mask[n] = 0;
		if (n && dl_match(mask, name))
			return 1;
	}
	return 0;
}

/* the backup folder met (letters' case aside: FAT's names are upper case, the folder typed may not be) */
static int same_dir(const char *skip, const char *path)
{
	if (!skip || !*skip)
		return 0;
	for (; *skip && *path; skip++, path++) {
		char a = *skip, b = *path;
		if (a >= 'a' && a <= 'z')
			a = (char)(a - 32);
		if (b >= 'a' && b <= 'z')
			b = (char)(b - 32);
		if (a != b)
			return 0;
	}
	return !*skip && !*path;
}

static int push(SCAN *s, const char *dir)
{
	char *d;
	if (s->nstack == s->capstack) {
		int cap = s->capstack ? s->capstack * 2 : 16;
		char **n = realloc(s->stack, cap * sizeof(char *));
		if (!n)
			return -1;
		s->stack = n;
		s->capstack = cap;
	}
	if (!(d = str_ndup(dir, (long)strlen(dir))))
		return -1;
	s->stack[s->nstack++] = d;
	return 0;
}

void scan_begin(SCAN *s, const SCANSET *set, MANIFEST *man)
{
	long i;
	memset(s, 0, sizeof(*s));
	s->set = *set;
	s->man = man;
	for (i = 0; man && i < man->n; i++)
		man->e[i].seen = 0;
}

typedef struct {
	SCAN *s;
	const char *dir;
	int fail;
	int first;			/* no file of this folder kept yet */
	int seen;			/* entries marked so far */
} LISTING;

void (*scan_turn)(void);

static int one(void *u, const FSENT *e)
{
	LISTING *l = u;
	SCAN *s = l->s;
	/* the machine's turns while a big folder is marked (50 files against a list of 300 took an 8 MHz ST
	   110 ms, 9 Dec 2026): the listing is read whole already, nothing of it is open */
	if (scan_turn && !(++l->seen & 15))
		scan_turn();
	char path[PATH_MAX_EB];
	long n = (long)strlen(l->dir);
	if (n + 1 + (long)strlen(e->name) + 1 > (long)sizeof(path))
		return 0;			/* a path too long for TOS anyway */
	memcpy(path, l->dir, n);
	if (n && path[n - 1] != '\\')
		path[n++] = '\\';
	strcpy(path + n, e->name);
	if (e->attr & FA_DIR) {
		if (s->mask || left_out(s->set.leaveout, e->name) || same_dir(s->set.skip, path))
			return 0;
		if (push(s, path) < 0)
			goto mem;
		return 0;
	}
	if (s->mask && !dl_match(s->mask, e->name))
		return 0;
	if (left_out(s->set.leaveout, e->name))
		return 0;
	if (s->nf == s->capf) {
		long cap = s->capf ? s->capf * 2 : 256;
		SFILE *f = realloc(s->f, cap * sizeof(SFILE));
		if (!f)
			goto mem;
		s->f = f;
		s->capf = cap;
	}
	{
		SFILE *f = &s->f[s->nf];
		MENT *m = s->man ? man_find(s->man, path) : 0;
		if (!(f->path = pool_dup(s, path)))
			goto mem;
		f->size = e->size;
		f->date = e->date;
		f->time = e->time;
		f->attr = e->attr;
		f->dir = (unsigned short)(n | (l->first ? SF_FIRST : 0));
		l->first = 0;
		f->mark = (unsigned char)scan_mark(&s->set, m, e);
		if (m)
			m->seen = 1;
		s->count[f->mark]++;
		if (f->mark != SM_SAME)
			s->send_bytes += (unsigned long)e->size;
		s->nf++;
	}
	return 0;
mem:
	l->fail = 1;
	return 1;
}

/* a root "C:\DOCS" (a folder) or "C:\*.ACC" (a mask in C:\) */
static int start_root(SCAN *s, const char *root)
{
	const char *last = strrchr(root, '\\');
	char dir[PATH_MAX_EB];
	if (last && (strchr(last, '*') || strchr(last, '?'))) {
		long n = last - root;
		if (n + 2 > (long)sizeof(dir))
			return 0;
		memcpy(dir, root, n);
		dir[n] = 0;
		if (n == 2)			/* "C:" -> "C:\" */
			strcpy(dir + 2, "\\");
		s->mask = last + 1;
		return push(s, dir);
	}
	s->mask = 0;
	return push(s, root);
}

int scan_step(SCAN *s)
{
	LISTING l;
	char *dir;
	if (s->done)
		return 0;
	if (!s->nstack) {
		if (s->root >= s->set.nroots) {
			long i;
			for (i = 0; s->man && i < s->man->n; i++)
				if (!s->man->e[i].seen)
					s->count[SM_DELETED]++;
			s->done = 1;
			return 0;
		}
		if (start_root(s, s->set.roots[s->root++]) < 0)
			goto mem;
		return 1;
	}
	dir = s->stack[--s->nstack];
	l.s = s;
	l.dir = dir;
	l.fail = 0;
	l.first = 1;
	l.seen = 0;
	if (fs_list(dir, one, &l) < 0) {
		s->unread++;
		str_copy(s->last_unread, dir, sizeof(s->last_unread));
	}
	free(dir);
	s->folders++;
	if (l.fail)
		goto mem;
	/* a mask root is one folder: the next root follows */
	if (!s->nstack)
		s->mask = 0;
	return 1;
mem:
	s->error = SE_MEMORY;
	return -1;
}

void scan_free(SCAN *s)
{
	long i;
	for (i = 0; i < s->nstack; i++)
		free(s->stack[i]);
	free(s->stack);
	free(s->f);
	while (s->pool) {
		void **b = s->pool;
		s->pool = *b;
		free(b);
	}
	memset(s, 0, sizeof(*s));
}
