/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * xfer.c - a backup set to the Gateway, a step at a time (xfer.h).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "xfer.h"
#include "plat.h"
#include "http.h"
#include "localgate.h"
#include "conn.h"
#include "crc32.h"
#include "util.h"

#define LIST_PIECE 32768L	/* a list request's most */
#define IO_MOST 16384L		/* a read's most (io_step) */
#define IO_QUICK 8UL		/* ms: a read quicker than this, the next one twice as big */
#define IO_SLOW 25UL		/* ms: one slower, the next half as big */
#define ANSWER_MAX (4L << 20)	/* a manifest's most: some 60,000 files */
#define QUERY 2048

void url_add(char *out, long size, const char *key, const char *value)
{
	static const char hex[] = "0123456789ABCDEF";
	long n = (long)strlen(out);
	const unsigned char *v = (const unsigned char *)value;
	if (n + (long)strlen(key) + 3 >= size)
		return;
	out[n++] = strchr(out, '?') ? '&' : '?';
	while (*key)
		out[n++] = *key++;
	out[n++] = '=';
	for (; *v && n + 4 < size; v++) {
		if ((*v >= 'A' && *v <= 'Z') || (*v >= 'a' && *v <= 'z') || (*v >= '0' && *v <= '9') ||
		    *v == '-' || *v == '.' || *v == '_' || *v == '~')
			out[n++] = (char)*v;
		else {
			out[n++] = '%';
			out[n++] = hex[*v >> 4];
			out[n++] = hex[*v & 15];
		}
	}
	out[n] = 0;
}

/* n in decimal into t (12 bytes), by subtracting powers of ten: the 68000 has no 32-bit divide, and
   snprintf's took an 8 MHz ST some 2.5 s over a backup of 300 files (9 Dec 2026) */
static const unsigned long tens[] = { 1000000000UL, 100000000UL, 10000000UL, 1000000UL, 100000UL, 10000UL,
				      1000UL, 100UL, 10UL, 1UL };

static int dec(char *t, unsigned long n)
{
	int i, k = 0;
	for (i = 0; i < 10; i++) {
		char d = '0';
		while (n >= tens[i]) {
			n -= tens[i];
			d++;
		}
		if (d != '0' || k || i == 9)
			t[k++] = d;
	}
	t[k] = 0;
	return k;
}

static void url_num(char *out, long size, const char *key, long v)
{
	char t[12];
	dec(t, (unsigned long)v);
	url_add(out, size, key, t);
}

/* a request's path and query, a and s given */
static void query(BACKUP *b, char *q, const char *what)
{
	snprintf(q, QUERY, "%s/v1/%s", b->base, what);
	url_add(q, QUERY, "a", b->atari);
	url_add(q, QUERY, "s", b->set);
}

static int fail(BACKUP *b, int error, const char *why)
{
	b->error = error;
	if (why)
		str_copy(b->why, why, sizeof(b->why));
	b->state = XS_FAILED;
	return -1;
}

/* one request: its HTTP status, the answer in ans; -1 when none came (b->error set) */
/* an exchange's sending, as conn_write's pieces go out: the time the last of them went (conn_tick) */
static long ex_out;
static unsigned long ex_sent_at;
static void (*ex_was)(void);

static void ex_tick(void)
{
	if (conn_bytes_out != ex_out) {
		ex_out = conn_bytes_out;
		ex_sent_at = pf_ms();
	}
	if (ex_was)
		ex_was();
}

/* an exchange with the Gateway in the log: "put 32768: 130 ms since the last, sent in 210, answered in 410" */
static void ex_log(BACKUP *b, const char *url, long n, unsigned long t0, unsigned long end)
{
	unsigned long gap = b->ex_end ? t0 - b->ex_end : 0, send = ex_sent_at ? ex_sent_at - t0 : 0,
		      answer = end - (ex_sent_at ? ex_sent_at : t0);
	const char *v = strstr(url, "/v1/");
	char t[120];
	int k = 0;
	b->ex_n++;
	b->ex_gap += gap;
	b->ex_send += send;
	b->ex_answer += answer;
	b->ex_end = end;
	if (!conn_logfile[0])
		return;
	v = v ? v + 4 : url;
	while (v[k] && v[k] != '?' && k < 12)
		k++;
	snprintf(t, sizeof(t), "%.*s %ld: %lu ms since the last, sent in %lu, answered in %lu", k, v, n, gap, send, answer);
	conn_log("EBACKUP", " -- ", t, (long)strlen(t));
}

/* a piece sent with http_send (pipelined): its sending timed; its answer comes with ask_recv */
static int ask_send(BACKUP *b, const char *url, const char *post, long post_len, unsigned long *t0,
		    unsigned long *sent)
{
	HTTPREQ q;
	char err[160];
	memset(&q, 0, sizeof(q));
	q.url = url;
	q.flags = HTTP_ANY;
	q.post = post;
	q.post_len = post_len;
	q.ctype = "application/octet-stream";
	q.timeout_ms = 30000;
	*t0 = pf_ms();
	if (!http_send(&q, err, sizeof(err))) {
		fail(b, conn_stop ? XE_STOPPED : XE_GATE, err);
		return 0;
	}
	*sent = pf_ms();
	return 1;
}

/* the answer to the piece in flight: its HTTP status, the answer in ans; -1 when none came (b->error set) */
static int ask_recv(BACKUP *b, SBUF *ans)
{
	HTTPREQ q;
	HTTPRESP rs;
	char err[160], t[140], url[240];
	unsigned long t1 = pf_ms(), end;
	int ok;
	/* (http_recv finds the connection by the server alone: the base, not the piece's whole request) */
	snprintf(url, sizeof(url), "%s/v1/put", b->base);
	memset(&q, 0, sizeof(q));
	q.url = url;
	q.flags = HTTP_ANY;
	q.post = "";			/* (a POST's answer) */
	q.timeout_ms = 30000;
	sb_reset(ans);
	b->pend = 0;
	ok = http_recv(&q, ans, ANSWER_MAX, &rs, err, sizeof(err));
	end = pf_ms();
	/* the log's: sent in its own time, answered in the time waited for it here (the rest came meanwhile) */
	b->ex_n++;
	b->ex_gap += b->ex_end && b->p_t0 > b->ex_end ? b->p_t0 - b->ex_end : 0;
	b->ex_send += b->p_sent - b->p_t0;
	b->ex_answer += end - t1;
	b->ex_end = end;
	if (conn_logfile[0]) {
		snprintf(t, sizeof(t), "put %ld (two in flight): sent in %lu, answer waited for %lu", b->p_n,
			 b->p_sent - b->p_t0, end - t1);
		conn_log("EBACKUP", " -- ", t, (long)strlen(t));
	}
	if (!ok) {
		fail(b, conn_stop ? XE_STOPPED : XE_GATE, err);
		return -1;
	}
	b->status = rs.status;
	if (rs.status == 507)
		return fail(b, XE_FULL, ans->s), -1;
	return rs.status;
}

static int ask(BACKUP *b, const char *url, const char *post, long post_len, SBUF *ans)
{
	HTTPREQ q;
	HTTPRESP rs;
	char err[160];
	unsigned long t0 = pf_ms();
	int ok, timed = !strncmp(url, "http:", 5);
	memset(&q, 0, sizeof(q));
	q.url = url;
	q.flags = HTTP_ANY;
	q.post = post;
	q.post_len = post_len;
	q.ctype = post_len ? "application/octet-stream" : "text/plain";
	q.timeout_ms = 30000;
	sb_reset(ans);
	if (timed) {
		ex_out = conn_bytes_out;
		ex_sent_at = 0;
		ex_was = conn_tick;
		conn_tick = ex_tick;
	}
	ok = gate_request(&q, ans, ANSWER_MAX, &rs, err, sizeof(err));
	if (timed) {
		conn_tick = ex_was;
		ex_log(b, url, post_len, t0, pf_ms());
	}
	if (!ok) {
		fail(b, conn_stop ? XE_STOPPED : XE_GATE, err);
		return -1;
	}
	b->status = rs.status;
	if (rs.status == 507)
		return fail(b, XE_FULL, ans->s), -1;
	return rs.status;
}

/* an answer that wasn't asked for: its first line said */
static int refused(BACKUP *b, SBUF *ans)
{
	char *nl;
	str_copy(b->why, ans->s ? ans->s : "", sizeof(b->why));
	if ((nl = strchr(b->why, '\n')))
		*nl = 0;
	return fail(b, b->status >= 400 ? XE_REFUSED : XE_ANSWER, 0);
}

int bk_begin(BACKUP *b, const char *gate, unsigned short port, const char *atari, const char *set,
	     const SCANSET *walk, short keep, short clearbit, long piece)
{
	memset(b, 0, sizeof(*b));
	/* port 0: gate is a base already ("file:D:\\BACKUP", a folder on a drive: localgate.h) */
	if (port)
		snprintf(b->base, sizeof(b->base), "http://%s:%u", gate, port);
	else
		str_copy(b->base, gate, sizeof(b->base));
	b->pipe = port != 0;		/* (a drive's store answers at once: nothing to overlap) */
	/* with two pieces in flight, a piece's whole in STinG's output buffer: the next is read while it goes
	   (a namespace rig at 1 Mbit/s, 215 ms a read: 16 KB 77 KB/s, 32000 111 KB/s; 10 Dec 2026) */
	if (b->pipe)
		http_upload_buf = 32000;
	str_copy(b->atari, atari, sizeof(b->atari));
	str_copy(b->set, set, sizeof(b->set));
	b->walk = *walk;
	b->keep = keep;
	b->clearbit = clearbit;
	b->piece = piece;
	b->state = XS_MANIFEST;
	if (!(b->buf = malloc(piece)))
		return fail(b, XE_MEMORY, 0), XE_MEMORY;
	/* the read ahead's: where there is room for it (and 64 KB more besides, for the lists), else none */
	if (port && fs_keep_open && (b->ahead = malloc(piece)) != 0) {
		void *room = malloc(65536L);
		if (room)
			free(room);
		else {
			free(b->ahead);
			b->ahead = 0;
		}
	}
	return 0;
}

/* the next file to send, from fi on; the list once there are none */
static void next_file(BACKUP *b)
{
	for (b->fi++; b->fi < b->scan.nf; b->fi++) {
		SFILE *f = &b->scan.f[b->fi];
		MENT *s;
		if (f->mark == SM_SAME || b->skip[b->fi])
			continue;
		s = man_find(&b->safe, f->path);
		if (s && s->size == f->size && s->date == f->date && s->time == f->time) {
			/* safe on the Gateway already, from a backup cut short */
			if (b->clearbit && (f->attr & FA_ARCH) && fs_clear_archive(f->path, f->size, f->date, f->time) == 0)
				b->bits_kept++;
			continue;
		}
		b->off = 0;
		b->crc = 0;
		b->tries = 1;
		b->state = XS_SEND;
		return;
	}
	b->li = 0;
	b->state = XS_LIST;
}

/* the file changed while it was read: read again from its start as it is now
   (its size, date and time taken again, so the list says what was sent), or
   left out after a second change, or when it is gone */
static void again(BACKUP *b)
{
	SFILE *f = &b->scan.f[b->fi];
	FSENT now;
	if (b->tries >= 2 || fs_stat(f->path, &now) < 0) {
		b->skip[b->fi] = 1;
		b->files_left_out++;
		next_file(b);
		return;
	}
	f->size = now.size;
	f->date = now.date;
	f->time = now.time;
	f->attr = now.attr;
	b->tries++;
	b->off = 0;
	b->crc = 0;
}

/* the wait for the Gateway's answer to a piece: the next piece of the file read ahead meanwhile (ahead_*), or at
   the file's last piece the next file opened (its first read then needs no open: an idea from 10 Dec 2026).
   Each of the wait's turns (pf_idle, conn.c's) does one read or a slice's CRC first, then the machine's turn */
static BACKUP *ahead_b;
static long ahead_from, ahead_n;	/* where the next piece starts in the file, and its size (0: the next file) */
static void (*ahead_was)(void);
static int ahead_opened;
/* the request handed to the network whole: conn_bytes_out from ahead_out0 on reaches ahead_need (its body and at
   least its first line). Before that, the read ahead waits: done while the piece was still going out, it kept
   the network waiting, and a piece arrived at the Gateway more slowly than with no read ahead at all (12 Dec
   2026) */
static long ahead_out0, ahead_need;

/* the file sent after this one, without next_file's doings: -1 none */
static long next_index(BACKUP *b)
{
	long i;
	for (i = b->fi + 1; i < b->scan.nf; i++)
		if (b->scan.f[i].mark != SM_SAME && !b->skip[i])
			return i;
	return -1;
}

static void ahead_idle(void)
{
	BACKUP *b = ahead_b;
	unsigned long t;
	if (b && conn_bytes_out - ahead_out0 < ahead_need)
		b = 0;			/* still going out: only the machine's turn */
	if (b && !ahead_n && !ahead_opened) {
		long i = next_index(b);
		ahead_opened = 1;
		if (i >= 0 && b->scan.f[i].size > 0) {
			t = pf_ms();
			fs_read(b->scan.f[i].path, 0, b->ahead, 0);	/* opened, kept open at its start */
			b->rd_ms += pf_ms() - t;
		}
	} else if (b && ahead_n && !b->ahead_bad && b->ahead_rd < ahead_n) {
		if (b->ahead_io < ahead_n && b->ahead_rd >= b->ahead_io) {
			long step = b->io_step > 0 ? b->io_step : b->read_step, want = ahead_n - b->ahead_io, r;
			if (b->read_step > 0 && want > step)
				want = step;
			t = pf_ms();
			r = fs_read(b->scan.f[b->fi].path, ahead_from + b->ahead_io, b->ahead + b->ahead_io, want);
			b->rd_ms += pf_ms() - t;
			b->opens++;
			if (r != want)
				b->ahead_bad = 1;
			else
				b->ahead_io += want;
		}
		t = pf_ms();
		while (!b->ahead_bad && b->ahead_rd < b->ahead_io) {
			long c = b->ahead_io - b->ahead_rd;
			if (b->read_step > 0 && c > b->read_step)
				c = b->read_step;
			b->ahead_crc = crc32_update(b->ahead_crc, b->ahead + b->ahead_rd, c);
			b->ahead_rd += c;
			if (pf_ms() - t >= (unsigned long)eb_slice_ms / 2)
				break;
		}
		b->crc_ms += pf_ms() - t;
	}
	if (ahead_was)
		ahead_was();
}

/* the piece read ahead taken as read (its buffer swapped in), or dropped */
static void ahead_take(BACKUP *b, int take)
{
	if (take && b->ahead && !b->ahead_bad && b->ahead_io > 0) {
		char *t = b->buf;
		b->buf = b->ahead;
		b->ahead = t;
		b->io = b->ahead_io;
		b->rd = b->ahead_rd;
		b->crc = b->ahead_crc;
		b->ahead_used++;
	}
	b->ahead_io = b->ahead_rd = 0;
	b->ahead_bad = 0;
}

/* the piece in flight's answer, as send_piece takes an answer: 1 taken, 0 its file to be sent again from its
   start (the state set for it), -1 failed */
static int piece_answer(BACKUP *b, SBUF *ans)
{
	SFILE *f = &b->scan.f[b->p_fi];
	int st = ask_recv(b, ans);
	if (st < 0)
		return -1;
	if (st == 409 || st == 422) {		/* the Gateway had it elsewhere, or the CRC differs: from its start */
		if (b->tries >= 3)
			return refused(b, ans);
		b->tries++;
		b->fi = b->p_fi;
		b->off = 0;
		b->crc = 0;
		b->rd = b->io = 0;
		b->have = 0;
		b->state = XS_SEND;
		return 0;
	}
	if (st != 200)
		return refused(b, ans);
	b->bytes_sent += b->p_n;
	if (!b->p_last)
		return 1;
	if (!ans->s || strncmp(ans->s, "safe", 4))
		return refused(b, ans);
	b->files_sent++;
	/* safe on the Gateway: only now the bit, where the file is as it was read */
	if (b->clearbit && (f->attr & FA_ARCH) && fs_clear_archive(f->path, f->size, f->date, f->time) == 0)
		b->bits_kept++;
	return 1;
}

/* the piece read, sent at once, then the last one's answer read: one answer outstanding at most */
static int send_piped(BACKUP *b, const char *q, long n, int last, SBUF *ans)
{
	unsigned long t0, sent;
	long fi = b->fi;
	int r;
	if (!ask_send(b, q, n ? (const char *)b->buf : "", n, &t0, &sent))
		return -1;
	r = b->pend ? piece_answer(b, ans) : 1;		/* the last one's (b->p_*) */
	b->p_last = (short)last;
	b->p_fi = fi;
	b->p_n = n;
	b->p_t0 = t0;
	b->p_sent = sent;
	b->pend = 1;
	if (r < 0)
		return -1;
	if (r == 0)		/* this one was sent on the last one's footing: its answer read and let go */
		return ask_recv(b, ans) < 0 ? -1 : 1;
	if (!last)
		b->off += n;
	else
		next_file(b);
	return 1;
}

static int send_piece(BACKUP *b, SBUF *ans)
{
	SFILE *f = &b->scan.f[b->fi];
	char q[QUERY];
	long n = f->size - b->off, r;
	int st, last;
	if (n > b->piece)
		n = b->piece;
	last = b->off + n >= f->size;
	if (!b->have) {
		/* steps for the disk, the next for the Gateway: the two in one took an 8 MHz ST over a job's
		   100 ms; and the piece read read_step bytes a step, its CRC with them (32 KB in one step took a
		   stock Falcon 105-155 ms, 8 Dec 2026) */
		unsigned long t;
		long want = n - b->io, c;
		/* a read when what is read is all checked: as much as the disk gives quickly (an open on a real
		   disk costs a directory search, and 8 reads a piece of 32 KB cost a Falcon's hard disk more than the
		   piece's sending; 9 Dec 2026), then the CRC of what is read, a read_step at a time, while the slice
		   lasts */
		if (b->rd >= b->io && want > 0) {
			long step = b->io_step > 0 ? b->io_step : b->read_step;
			/* a file not kept open (the accessory on a single-tasking TOS) is sought again at each read, and
			   the seek alone, deep in a big file, outlasts any turn (435 ms at 6 MB, an emulated Falcon's IDE
			   disk, 12 Dec 2026): the whole piece in one read there, a quarter of the seeks of 8 KB reads */
			if (!fs_keep_open)
				step = want;
			if (b->read_step > 0 && want > step)
				want = step;
			t = pf_ms();
			r = fs_read(f->path, b->off + b->io, b->buf + b->io, want);
			t = pf_ms() - t;
			b->rd_ms += t;
			b->opens++;
			if (r != want) {		/* shorter, or gone: it changed */
				b->rd = b->io = 0;
				again(b);
				return 1;
			}
			b->io += want;
			if (b->read_step > 0 && want == step) {
				if (t < IO_QUICK && step < IO_MOST)
					b->io_step = step * 2;
				else if (t > IO_SLOW && step > b->read_step)
					b->io_step = step / 2;
			}
		}
		t = pf_ms();
		do {
			c = b->io - b->rd;
			if (b->read_step > 0 && c > b->read_step)
				c = b->read_step;
			b->crc = crc32_update(b->crc, b->buf + b->rd, c);
			b->rd += c;
		} while (b->rd < b->io && b->read_step > 0 && pf_ms() - t < (unsigned long)eb_slice_ms / 2);
		b->crc_ms += pf_ms() - t;
		if (b->rd < n)
			return 1;
		b->rd = b->io = 0;
		if (last) {
			FSENT now;
			if (fs_stat(f->path, &now) < 0 || now.size != f->size || now.date != f->date ||
			    now.time != f->time) {
				/* it changed (or went) while it was read: from its start once more */
				again(b);
				return 1;
			}
		}
		b->have = 1;
		return 1;
	}
	b->have = 0;
	query(b, q, "put");
	url_add(q, QUERY, "p", f->path);
	url_num(q, QUERY, "off", b->off);
	url_num(q, QUERY, "size", f->size);
	url_num(q, QUERY, "date", f->date);
	url_num(q, QUERY, "time", f->time);
	url_num(q, QUERY, "attr", f->attr);
	if (last) {
		char c[12];
		static const char hx[] = "0123456789abcdef";
		int k;
		unsigned long v = b->crc;
		for (k = 7; k >= 0; k--, v >>= 4)
			c[k] = hx[v & 15];
		c[8] = 0;
		url_add(q, QUERY, "crc", c);
	}
	if (b->pipe)
		return send_piped(b, q, n, last, ans);
	if (b->ahead && fs_keep_open && !strncmp(q, "http:", 5)) {
		ahead_b = b;
		ahead_from = b->off + n;
		ahead_n = last ? 0 : (f->size - ahead_from > b->piece ? b->piece : f->size - ahead_from);
		ahead_opened = 0;
		b->ahead_io = b->ahead_rd = 0;
		b->ahead_bad = 0;
		b->ahead_crc = b->crc;
		ahead_out0 = conn_bytes_out;
		ahead_need = n + (long)strlen(q);
		ahead_was = pf_idle;
		pf_idle = ahead_idle;
	}
	st = ask(b, q, n ? (const char *)b->buf : "", n, ans);
	if (ahead_b) {
		pf_idle = ahead_was;
		ahead_b = 0;
	}
	ahead_take(b, st == 200 && !last);
	if (st < 0)
		return -1;
	if (st == 409 || st == 422) {		/* the Gateway had it elsewhere, or the CRC differs: from its start */
		if (b->tries >= 3)
			return refused(b, ans);
		b->tries++;
		b->off = 0;
		b->crc = 0;
		return 1;
	}
	if (st != 200)
		return refused(b, ans);
	b->bytes_sent += n;
	if (!last) {
		b->off += n;
		return 1;
	}
	if (!ans->s || strncmp(ans->s, "safe", 4))
		return refused(b, ans);
	b->files_sent++;
	/* safe on the Gateway: only now the bit, where the file is as it was read */
	if (b->clearbit && (f->attr & FA_ARCH) && fs_clear_archive(f->path, f->size, f->date, f->time) == 0)
		b->bits_kept++;
	next_file(b);
	return 1;
}

unsigned short eb_slice_ms = 40;

static unsigned long xturn_at;

static void xturn(void)
{
	if (pf_ms() - xturn_at >= eb_slice_ms) {
		if (pf_idle)
			pf_idle();
		xturn_at = pf_ms();
	}
}

static void put_num(SBUF *s, unsigned long n)
{
	char t[12];
	sb_add(s, t, dec(t, n));
}

static int send_list(BACKUP *b, SBUF *ans)
{
	char q[QUERY];
	int st, first;
	if (!b->have) {
		/* the part made a slice a step (40 ms at most), then sent the step after it fills or the list ends:
		   300 lines in one step took an 8 MHz ST 1.5 s with sb_printf (9 Dec 2026), so the numbers by hand */
		unsigned long t0 = pf_ms();
		if (!b->lmaking) {
			sb_init(&b->lpart);
			b->list_first = b->li == 0;
			b->lmaking = 1;
		}
		while (b->li < b->scan.nf && b->lpart.len < LIST_PIECE - 600) {
			SFILE *f = &b->scan.f[b->li++];
			if (b->skip[b->li - 1])
				continue;
			put_num(&b->lpart, (unsigned long)f->size);
			sb_addc(&b->lpart, '\t');
			put_num(&b->lpart, f->date);
			sb_addc(&b->lpart, '\t');
			put_num(&b->lpart, f->time);
			sb_addc(&b->lpart, '\t');
			put_num(&b->lpart, f->attr);
			sb_addc(&b->lpart, '\t');
			sb_adds(&b->lpart, f->path);
			sb_addc(&b->lpart, '\n');
			if (pf_ms() - t0 >= eb_slice_ms)
				break;
		}
		if (b->li < b->scan.nf && b->lpart.len < LIST_PIECE - 600)
			return 1;		/* more lines at the next step */
		b->list_len = b->lpart.len;
		b->list = b->lpart.len ? sb_steal(&b->lpart) : 0;
		sb_free(&b->lpart);
		b->lmaking = 0;
		b->have = 1;
		return 1;
	}
	b->have = 0;
	first = b->list_first;
	query(b, q, "list");
	if (first)
		url_add(q, QUERY, "first", "1");
	st = ask(b, q, b->list ? b->list : "", b->list_len, ans);
	free(b->list);
	b->list = 0;
	if (st < 0)
		return -1;
	if (st != 200)
		return refused(b, ans);
	if (b->li >= b->scan.nf)
		b->state = XS_COMMIT;
	return 1;
}

static int commit(BACKUP *b, SBUF *ans)
{
	char q[QUERY], *p, *nl;
	int st;
	query(b, q, "commit");
	url_num(q, QUERY, "keep", b->keep);
	st = ask(b, q, "", 0, ans);
	if (st < 0)
		return -1;
	if (st == 200 && ans->s) {
		long i;
		for (i = 0; ans->s[i] && ans->s[i] != '\t' && ans->s[i] != '\n' && i < (long)sizeof(b->version) - 1; i++)
			b->version[i] = ans->s[i];
		b->version[i] = 0;
		b->state = XS_DONE;
		return 0;
	}
	if (st != 409 || !ans->s || strncmp(ans->s, "missing ", 8) || ++b->rounds > 2)
		return refused(b, ans);
	/* files the Gateway has in no version (a version removed by hand, say): sent, then commit again */
	for (p = strchr(ans->s, '\n'); p && *++p; p = nl) {
		long i;
		if ((nl = strchr(p, '\n')))
			*nl = 0;
		for (i = 0; i < b->scan.nf; i++)
			if (!strcmp(b->scan.f[i].path, p)) {
				b->scan.f[i].mark = SM_CHANGED;
				b->skip[i] = 0;
				break;
			}
		if (!nl)
			break;
	}
	man_free(&b->safe);
	b->fi = -1;
	next_file(b);
	return 1;
}

int bk_step(BACKUP *b)
{
	SBUF ans;
	char q[QUERY];
	int st, r = 1;
	if (b->state == XS_DONE)
		return 0;
	if (b->state == XS_FAILED)
		return -1;
	if (conn_stop)
		return fail(b, XE_STOPPED, 0);
	sb_init(&ans);
	switch (b->state) {
	case XS_MANIFEST:
	case XS_BEGIN:
		query(b, q, b->state == XS_MANIFEST ? "manifest" : "begin");
		st = b->state == XS_MANIFEST ? ask(b, q, 0, 0, &ans) : ask(b, q, "", 0, &ans);
		if (st < 0) {
			r = -1;
			break;
		}
		if (st != 200) {
			r = refused(b, &ans);
			break;
		}
		{
			long len = ans.len;
			char *text = sb_steal(&ans);
			int ok;
			man_turn = xturn;	/* a long list: the machine's turns while it is read (300 files took an ST 475 ms) */
			xturn_at = pf_ms() - eb_slice_ms;	/* the first at once: the request before it took its share */
			ok = man_parse(b->state == XS_MANIFEST ? &b->man : &b->safe, text, len);
			man_turn = 0;
			if (!ok) {
				r = fail(b, XE_ANSWER, "not a backup list");
				break;
			}
		}
		if (b->state == XS_MANIFEST) {
			scan_begin(&b->scan, &b->walk, &b->man);
			b->state = XS_SCAN;
		} else {
			b->fi = -1;
			next_file(b);
		}
		break;
	case XS_SCAN:
		scan_turn = xturn;
		xturn_at = pf_ms();
		r = scan_step(&b->scan);
		scan_turn = 0;
		if (r < 0) {
			r = fail(b, XE_MEMORY, 0);
			break;
		}
		if (r == 0 && b->compare) {
			b->state = XS_DONE;	/* the marks are what Compare wanted */
			break;
		}
		if (r == 0) {
			if (!(b->skip = calloc(b->scan.nf + 1, 1))) {
				r = fail(b, XE_MEMORY, 0);
				break;
			}
			b->state = XS_BEGIN;
			r = 1;
		}
		break;
	case XS_SEND:
		r = send_piece(b, &ans);
		break;
	case XS_LIST:
		if (b->pend) {			/* the last piece's answer first */
			r = piece_answer(b, &ans);
			if (r >= 0)
				r = 1;
			break;
		}
		r = send_list(b, &ans);
		break;
	case XS_COMMIT:
		r = commit(b, &ans);
		break;
	}
	sb_free(&ans);
	return r;
}

void bk_free(BACKUP *b)
{
	fs_close_all();		/* the file kept open from read to read */
	if (b->pend) {
		/* an answer never read (stopped, failed): its connection closed, not left for another request */
		http_close_all();
		b->pend = 0;
	}
	man_free(&b->man);
	man_free(&b->safe);
	scan_free(&b->scan);
	free(b->skip);
	free(b->buf);
	free(b->ahead);
	b->ahead = 0;
	free(b->list);
	if (b->lmaking)
		sb_free(&b->lpart);
	b->lmaking = 0;
	b->skip = 0;
	b->buf = 0;
	b->list = 0;
}
