/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * restore.c - files brought back from the Gateway a step at a time (restore.h).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "restore.h"
#include "xfer.h"
#include "scan.h"
#include "http.h"
#include "localgate.h"
#include "conn.h"
#include "crc32.h"
#include "util.h"

#define QUERY 2048
#define POOL_BLOCK 8192L

static char *pool_dup(RESTORE *r, const char *s)
{
	long n = (long)strlen(s) + 1;
	char *p;
	if (n > r->left) {
		long size = n + (long)sizeof(void *) > POOL_BLOCK ? n + (long)sizeof(void *) : POOL_BLOCK;
		void **b = malloc(size);
		if (!b)
			return 0;
		*b = r->pool;
		r->pool = b;
		r->at = (char *)(b + 1);
		r->left = size - (long)sizeof(void *);
	}
	p = r->at;
	memcpy(p, s, n);
	r->at += n;
	r->left -= n;
	return p;
}

static int fail(RESTORE *r, int error, const char *why)
{
	r->error = error;
	if (why)
		str_copy(r->why, why, sizeof(r->why));
	r->state = RS_FAILED;
	return -1;
}

int rs_begin(RESTORE *r, const char *gate, unsigned short port, const char *atari, const char *set,
	     const char *version, short askover, long piece)
{
	memset(r, 0, sizeof(*r));
	/* port 0: gate is a base already ("file:D:\\BACKUP", a folder on a drive: localgate.h) */
	if (port)
		snprintf(r->base, sizeof(r->base), "http://%s:%u", gate, port);
	else
		str_copy(r->base, gate, sizeof(r->base));
	str_copy(r->atari, atari, sizeof(r->atari));
	str_copy(r->set, set, sizeof(r->set));
	str_copy(r->version, version, sizeof(r->version));
	r->askover = askover;
	r->piece = piece > 0 ? piece : 8192;
	return 0;
}

int rs_add(RESTORE *r, const char *src, const char *dest, long size, unsigned short date, unsigned short time,
	   unsigned char attr, unsigned long crc)
{
	RITEM *e;
	if (r->n == r->cap) {
		long cap = r->cap ? r->cap * 2 : 64;
		RITEM *it = realloc(r->it, cap * sizeof(RITEM));
		if (!it)
			return -1;
		r->it = it;
		r->cap = cap;
	}
	e = &r->it[r->n];
	if (!(e->src = pool_dup(r, src)) || !(e->dest = pool_dup(r, dest)))
		return -1;
	e->size = size;
	e->date = date;
	e->time = time;
	e->attr = attr;
	e->crc = crc;
	r->bytes_total += size;
	r->n++;
	return 0;
}

/* the temporary file beside dest: its folder and EBACKUP.$$$ (8.3, one at a time) */
static void tmp_of(RESTORE *r, const char *dest)
{
	const char *bs = strrchr(dest, '\\');
	long n = bs ? (long)(bs - dest) + 1 : 0;
	if (n + 12 >= (long)sizeof(r->tmp))
		n = 0;
	memcpy(r->tmp, dest, n);
	strcpy(r->tmp + n, "ebackup.$$$");
}

static void next(RESTORE *r)
{
	r->i++;
	r->off = 0;
	r->crc = 0;
	r->asked = 0;
	if (r->i >= r->n)
		r->state = RS_DONE;
}

void rs_answer(RESTORE *r, int answer)
{
	if (r->state != RS_ASK)
		return;
	if (answer == RA_CANCEL) {
		fail(r, XE_STOPPED, 0);
		return;
	}
	r->state = RS_RUN;
	if (answer == RA_SKIP) {
		r->files_skipped++;
		next(r);
		return;
	}
	r->asked = 1;
}

/* the file's last bytes in: checked, put in its place, dated */
static int finish(RESTORE *r, RITEM *e)
{
	if (r->crc != e->crc) {
		fs_remove(r->tmp);
		return fail(r, XE_ANSWER, "a file came back different from the one backed up");
	}
	if (fs_replace(r->tmp, e->dest) < 0) {
		fs_remove(r->tmp);
		return fail(r, XE_DISK, e->dest);
	}
	fs_settime(e->dest, e->date, e->time);
	fs_setattr(e->dest, e->attr);
	r->files_done++;
	next(r);
	return r->state == RS_DONE ? 0 : 1;
}

int rs_step(RESTORE *r)
{
	RITEM *e;
	HTTPREQ q;
	HTTPRESP rs;
	SBUF body;
	char url[QUERY], err[160];
	long n, w;
	if (r->state == RS_DONE || !r->n)
		return r->state = RS_DONE, 0;
	if (r->state == RS_FAILED)
		return -1;
	if (conn_stop)
		return fail(r, XE_STOPPED, 0);
	if (r->state == RS_ASK)
		return 2;
	e = &r->it[r->i];
	if (r->off == 0) {
		FSENT now;
		if (!r->asked && r->askover && fs_stat(e->dest, &now) == 0) {
			r->state = RS_ASK;
			return 2;
		}
		if (fs_mkdirs(e->dest) < 0)
			return fail(r, XE_DISK, e->dest);
		tmp_of(r, e->dest);
		if (e->size == 0) {		/* nothing to fetch: an empty file */
			if (fs_write(r->tmp, 0, "", 0) < 0)
				return fail(r, XE_DISK, e->dest);
			return finish(r, e);
		}
	}
	n = e->size - r->off;
	if (n > r->piece)
		n = r->piece;
	snprintf(url, sizeof(url), "%s/v1/file", r->base);
	url_add(url, sizeof(url), "a", r->atari);
	url_add(url, sizeof(url), "s", r->set);
	url_add(url, sizeof(url), "v", r->version);
	url_add(url, sizeof(url), "p", e->src);
	memset(&q, 0, sizeof(q));
	q.url = url;
	q.flags = HTTP_OCTET;
	q.timeout_ms = 30000;
	q.range_from = r->off;
	q.range_to = r->off + n - 1;
	sb_init(&body);
	if (!gate_request(&q, &body, n + 16, &rs, err, sizeof(err))) {
		sb_free(&body);
		return fail(r, conn_stop ? XE_STOPPED : XE_GATE, err);
	}
	r->status = rs.status;
	if ((rs.status != 206 && !(rs.status == 200 && r->off == 0 && body.len == e->size)) || body.len != n) {
		if (rs.status == 200 && r->off == 0 && body.len > n) {
			/* (a server that keeps no ranges sends it whole: written whole) */
			n = body.len;
		} else {
			str_copy(r->why, body.s ? body.s : "", sizeof(r->why));
			sb_free(&body);
			return fail(r, rs.status >= 400 ? XE_REFUSED : XE_ANSWER, 0);
		}
	}
	w = fs_write(r->tmp, r->off, body.s, n);
	if (w != n) {
		sb_free(&body);
		fs_remove(r->tmp);
		return fail(r, XE_DISK, e->dest);
	}
	r->crc = crc32_update(r->crc, body.s, n);
	sb_free(&body);
	r->off += n;
	r->bytes_done += n;
	if (r->off >= e->size)
		return finish(r, e);
	return 1;
}

void rs_free(RESTORE *r)
{
	fs_close_all();		/* a file kept open from write to write (a restore stopped half way) */
	while (r->pool) {
		void **b = r->pool;
		r->pool = *b;
		free(b);
	}
	free(r->it);
	r->it = 0;
}
