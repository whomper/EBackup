/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * plat_tos.c - plat.h for TOS: GEMDOS files, the 200 Hz clock, NatFeats.
 */
#include <string.h>
#include "tos.h"
#include "plat.h"

void (*pf_idle)(void);

int pf_open(const char *path, int mode)
{
	long h;
	if (mode == PF_READ)
		h = Fopen(path, 0);
	else if (mode == PF_WRITE)
		h = Fcreate(path, 0);
	else {
		h = Fopen(path, mode == PF_UPDATE ? 2 : 1);
		if (mode == PF_APPEND) {
			if (h < 0)
				h = Fcreate(path, 0);
			else
				Fseek(0, (short)h, 2);
		}
	}
	return h < 0 ? -1 : (int)h;
}

long pf_read(int h, void *buf, long n)
{
	return Fread((short)h, n, buf);
}

long pf_write(int h, const void *buf, long n)
{
	return Fwrite((short)h, n, buf);
}

void pf_close(int h)
{
	Fclose((short)h);
}

long pf_seek(int h, long off)
{
	return Fseek(off, (short)h, 0);
}

long pf_handle_size(int h)
{
	long n = Fseek(0, (short)h, 2);
	Fseek(0, (short)h, 0);
	return n;
}

long pf_size(const char *path)
{
	int h = pf_open(path, PF_READ);
	long n;
	if (h < 0)
		return -1;
	n = pf_handle_size(h);
	pf_close(h);
	return n;
}

int pf_exists(const char *path)
{
	return pf_size(path) >= 0;
}

int pf_remove(const char *path)
{
	return Fdelete(path) < 0 ? -1 : 0;
}

int pf_rename(const char *from, const char *to)
{
	return Frename(from, to) < 0 ? -1 : 0;
}

void pf_now(PFTIME *t)
{
	unsigned d = (unsigned)Tgetdate(), m = (unsigned)Tgettime();
	t->year = (short)(1980 + (d >> 9));
	t->mon = (short)(d >> 5 & 15);
	t->day = (short)(d & 31);
	t->hour = (short)(m >> 11);
	t->min = (short)(m >> 5 & 63);
	t->sec = (short)((m & 31) * 2);
}

unsigned long pf_ms(void)
{
	return tos_ms();
}

void pf_debug(const char *s)
{
	nf_debug(s);
}

void pf_entropy(unsigned char *buf, int n)
{
	int i;
	for (i = 0; i < n; i++) {
		unsigned long t = tos_ms();
		buf[i] = (unsigned char)(t ^ t >> 8 ^ (unsigned long)i * 131);
	}
}
