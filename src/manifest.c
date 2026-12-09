/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * manifest.c - backupgate's list of a version's files, parsed in place
 * (manifest.h). On a 68000 the per-line work is a few compares and the
 * number reads; the hash is common's str_hash, the slots a power of two,
 * so no division.
 */
#include <stdlib.h>
#include <string.h>
#include "manifest.h"
#include "util.h"

void (*man_turn)(void);

static long num_at(char **p, int hex)
{
	long n = 0;
	char *s = *p;
	for (;; s++) {
		char c = *s;
		int d;
		if (c >= '0' && c <= '9')
			d = c - '0';
		else if (hex && (c | 0x20) >= 'a' && (c | 0x20) <= 'f')
			d = (c | 0x20) - 'a' + 10;
		else
			break;
		/* shifts, not a multiply: a 32-bit one is a routine on a 68000 */
		n = hex ? (n << 4) + d : (n << 3) + (n << 1) + d;
	}
	*p = s;
	return n;
}

/* one field of a line: its number, and past the TAB; -1 when the line is bad */
static int field(char **p, long *out, int hex)
{
	char *s = *p;
	*out = num_at(&s, hex);
	if (s == *p || *s != '\t')
		return -1;
	*p = s + 1;
	return 0;
}

int man_parse(MANIFEST *m, char *text, long len)
{
	char *p = text, *end = text + len, *nl;
	long count = 0, i, slots;
	memset(m, 0, sizeof(*m));
	if (!text)
		return 0;
	m->text = text;
	if (len < 10 || memcmp(text, "EBACKUP 1 ", 10))
		goto bad;
	p += 10;
	for (i = 0; p < end && *p != ' ' && *p != '\n' && i < (long)sizeof(m->version) - 1; i++)
		m->version[i] = *p++;
	if (!strcmp(m->version, "-"))
		m->version[0] = 0;
	nl = memchr(p, '\n', end - p);
	if (!nl)
		goto bad;
	p = nl + 1;
	/* lines first, so the tables are taken once at their size: by memchr, a line a call (a byte loop over
	   300 files' list took an 8 MHz ST 100 ms in one go, 9 Dec 2026), with the turns */
	for (char *q = p; q < end && (q = memchr(q, '\n', end - q)); q++)
		if (!(++count & 63) && man_turn)
			man_turn();
	if (count) {
		m->e = malloc(count * sizeof(MENT));
		for (slots = 16; slots < count * 2; slots <<= 1)
			;
		m->slot = calloc(slots, sizeof(long));
		if (!m->e || !m->slot)
			goto bad;
		m->mask = slots - 1;
	}
	while (p < end) {
		MENT *e = &m->e[m->n];
		long v;
		nl = memchr(p, '\n', end - p);
		if (!nl)
			break;
		*nl = 0;
		if (field(&p, &e->size, 0) < 0 || field(&p, &v, 0) < 0)
			goto bad;
		e->date = (unsigned short)v;
		if (field(&p, &v, 0) < 0)
			goto bad;
		e->time = (unsigned short)v;
		if (field(&p, &v, 0) < 0)
			goto bad;
		e->attr = (unsigned char)(v & ~0x20);
		if (field(&p, (long *)&e->crc, 1) < 0)
			goto bad;
		if (!*p)
			goto bad;
		e->path = p;
		e->seen = 0;
		i = (long)(str_hash(p) & (unsigned long)m->mask);
		while (m->slot[i])
			i = (i + 1) & m->mask;
		m->slot[i] = ++m->n;
		p = nl + 1;
		if (man_turn && !(m->n & 15))
			man_turn();
	}
	return 1;
bad:
	man_free(m);
	return 0;
}

MENT *man_find(const MANIFEST *m, const char *path)
{
	long i;
	if (!m->n)
		return 0;
	i = (long)(str_hash(path) & (unsigned long)m->mask);
	while (m->slot[i]) {
		MENT *e = &m->e[m->slot[i] - 1];
		if (!strcmp(e->path, path))
			return e;
		i = (i + 1) & m->mask;
	}
	return 0;
}

void man_free(MANIFEST *m)
{
	free(m->e);
	free(m->slot);
	free(m->text);
	memset(m, 0, sizeof(*m));
}
