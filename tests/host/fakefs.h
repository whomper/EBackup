/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/* fakefs.h - the host tests' file system (fakefs.c) */
#ifndef FAKEFS_H
#define FAKEFS_H
#include "scan.h"

#define FAKE_MAX 4096
typedef struct {
	char path[256];
	long size;
	unsigned short date, time;
	unsigned char attr;
	unsigned char *data;	/* written by Restore (fs_write); 0: the bytes made from its path */
} FAKEFILE;

extern FAKEFILE fake_fs[FAKE_MAX];
extern int fake_n, fake_lists;
extern const char *fake_unreadable;
void fake_clear(void);
void fake_add(const char *path, long size, unsigned short date, unsigned short time, unsigned char attr);
FAKEFILE *fake_find(const char *path);
unsigned char fake_at(const FAKEFILE *f, long at);	/* its byte at, written or made */
extern const char *fake_change_path;
extern int fake_change_at, fake_change_every, fake_reads, fake_bit_clears;
/* a slow disk: each read costs fake_read_ms, and fake_read_us_kb more a KB (a hard disk whose read costs mostly
   its own, whatever its size) */
extern int fake_read_ms, fake_read_us_kb;
unsigned char fake_byte(const FAKEFILE *f, long at);
#endif
