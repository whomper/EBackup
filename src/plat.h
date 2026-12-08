/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * plat.h - what common's code (futil.c, net_tos.c, conn.c, http.c) and EBackup's
 * need from the machine: files, the clock, TCP. Implemented for TOS/GEM
 * in atari/plat_tos.c; net_* by common's net_tos.c (STinG or MiNTnet).
 */
#ifndef PLAT_H
#define PLAT_H

#include <stddef.h>

#ifdef __m68k__
#define PF_SEP '\\'
#else
#define PF_SEP '/'
#endif

/* ---- files ---- */
#define PF_READ   0
#define PF_WRITE  1	/* create or truncate */
#define PF_APPEND 2
#define PF_UPDATE 3	/* an existing file, written over in place */

int  pf_open(const char *path, int mode);	/* handle >= 0, < 0 on error */
long pf_read(int h, void *buf, long n);
long pf_write(int h, const void *buf, long n);
void pf_close(int h);
long pf_seek(int h, long off);			/* from the start; new position or < 0 */
long pf_handle_size(int h);			/* an open file's size, its place left at the start */
extern long (*pf_size_open)(int h);		/* futil.c's pf_load uses it when set */
long pf_size(const char *path);			/* -1 if missing */
int  pf_exists(const char *path);
int  pf_remove(const char *path);
int  pf_rename(const char *from, const char *to);

/* whole files (common's futil.c): pf_load a malloc'ed NUL-terminated copy */
char *pf_load(const char *path, long *len);
int   pf_save(const char *path, const void *data, long len);
extern void (*pf_save_turn)(void);
int  pf_wopen(const char *path);
long pf_wwrite(int h, const void *data, long len);
int  pf_wclose(int h, const char *path, int keep);

/* ---- time ---- */
typedef struct {
	short year, mon, day, hour, min, sec;
} PFTIME;

void pf_now(PFTIME *t);		/* local wall clock */
unsigned long pf_ms(void);	/* monotonic milliseconds (5 ms steps on TOS) */
void pf_debug(const char *s);	/* the emulator's console (NatFeats) */
void pf_entropy(unsigned char *buf, int n);

/* ---- TCP (common's net_tos.c) ---- */
int  net_init(void);			/* 1 if a TCP/IP stack is present */
const char *net_stack(void);		/* "STinG", "MiNTnet" */
int  net_open(const char *host, unsigned short port, char *err, int errlen);
long net_write(int h, const void *buf, long n);	/* bytes sent or < 0 */
long net_read(int h, void *buf, long max);	/* non-blocking: > 0 read, 0 nothing yet, < 0 closed */
void net_close(int h);
void net_close_wait(int h, int seconds);

/* the UI keeps the screen alive (and hears Esc) while a call waits */
extern void (*pf_idle)(void);

static inline unsigned short div16(unsigned long n, unsigned short d)
{
#if defined(__mc68000__) || defined(__m68k__)
	__asm__("divu.w %1,%0" : "+d"(n) : "dm"(d));
	return (unsigned short)n;
#else
	return (unsigned short)(n / d);
#endif
}

#endif
