/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * localgate.c - backupgate's requests answered from a folder on a drive
 * (localgate.h says the layout).
 */
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include "localgate.h"
#include "manifest.h"
#include "xfer.h"
#include "scan.h"
#include "plat.h"
#include "conn.h"
#include "crc32.h"
#include "util.h"

#define LP 300			/* a path in the store */
#define NQ 12			/* a request's keys */
#define MAXV 200		/* versions a set (Settings keeps up to 99) */
#define LIST_MAX (1L << 20)

typedef struct {
	char root[160];		/* the folder chosen, without its last '\' */
	char verb[16];
	const char *key[NQ];
	char *val[NQ];
	int nq;
	char qbuf[1200];
	char dir[LP];		/* the set's folder: root\DIR */
} LREQ;

typedef struct {
	long num, files, bytes;
	char name[24];
} LVER;

/* a set's list of versions, 7 KB: on the heap for a request, not on the stack (the accessory's stack is 16 KB, and
   a commit held three of them: they ran into its program's own words, 9 Dec 2026). One a role, taken when
   first needed and given back at the request's end (lg_request) */
enum { VL_REQ, VL_COMMIT, VL_OLD, VL_N };
static LVER *vl[VL_N];

static LVER *vl_take(int k)
{
	if (!vl[k])
		vl[k] = malloc(MAXV * sizeof(LVER));
	return vl[k];
}

static void vl_free(void)
{
	int k;
	for (k = 0; k < VL_N; k++) {
		free(vl[k]);
		vl[k] = 0;
	}
}

/* ---- small helpers ---- */

static unsigned long turn_at;

/* the machine's turn now and then, as http.c's waits give it */
static void turn(void)
{
	unsigned long now = pf_ms();
	if (now - turn_at >= eb_slice_ms) {
		if (pf_idle)
			pf_idle();
		turn_at = pf_ms();
	}
}

static int hexv(int c)
{
	return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

/* numbers read and written by hand: the C library's took an 8 MHz ST some 5 ms a line of a list (9 Dec 2026) */
static long fnum(const char *s)
{
	long n = 0;
	int neg = *s == '-';
	for (s += neg; *s >= '0' && *s <= '9'; s++)
		n = (n << 3) + (n << 1) + (*s - '0');
	return neg ? -n : n;
}

static unsigned long fhex(const char *s)
{
	unsigned long n = 0;
	for (; hexv(*s) >= 0; s++)
		n = (n << 4) + (unsigned long)hexv(*s);
	return n;
}

/* by subtracting powers of ten: no 32-bit divide on a 68000 */
static int dec(char *t, unsigned long n)
{
	static const unsigned long tens[] = { 1000000000UL, 100000000UL, 10000000UL, 1000000UL, 100000UL,
					      10000UL, 1000UL, 100UL, 10UL, 1UL };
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

static void put_dec(SBUF *b, unsigned long n)
{
	char t[12];
	sb_add(b, t, dec(t, n));
}

static void put_hex8(SBUF *b, unsigned long n)
{
	static const char hx[] = "0123456789abcdef";
	char t[8];
	int i;
	for (i = 7; i >= 0; i--, n >>= 4)
		t[i] = hx[n & 15];
	sb_add(b, t, 8);
}

/* a list's line: size TAB date TAB time TAB attributes TAB crc TAB path NL */
static void put_line(SBUF *b, long size, unsigned date, unsigned time, unsigned attr, unsigned long crc, const char *path)
{
	put_dec(b, (unsigned long)size);
	sb_addc(b, '\t');
	put_dec(b, date);
	sb_addc(b, '\t');
	put_dec(b, time);
	sb_addc(b, '\t');
	put_dec(b, attr);
	sb_addc(b, '\t');
	put_hex8(b, crc);
	sb_addc(b, '\t');
	sb_adds(b, path);
	sb_addc(b, '\n');
}

int lg_is_local(const char *url)
{
	return url && !strncmp(url, "file:", 5);
}

static const char *arg(LREQ *r, const char *key)
{
	int i;
	for (i = 0; i < r->nq; i++)
		if (!strcmp(r->key[i], key))
			return r->val[i];
	return 0;
}

static long qnum(LREQ *r, const char *key, long dflt)
{
	const char *v = arg(r, key);
	return v && *v ? fnum(v) : dflt;
}

/* "file:D:\BACKUP\/v1/put?a=..": the folder, the request and its keys, decoded */
static int parse(LREQ *r, const char *url)
{
	const char *v1 = 0, *p, *q;
	char *o, *end;
	long n;
	memset(r, 0, sizeof(*r));
	for (p = url + 5; (p = strstr(p, "/v1/")); p++)
		v1 = p;
	if (!v1)
		return -1;
	n = v1 - (url + 5);
	while (n > 0 && url[5 + n - 1] == '\\')
		n--;
	if (n < 2 || n >= (long)sizeof(r->root))
		return -1;
	memcpy(r->root, url + 5, n);
	r->root[n] = 0;
	p = v1 + 4;
	for (n = 0; *p && *p != '?' && n < (long)sizeof(r->verb) - 1; p++)
		r->verb[n++] = *p;
	r->verb[n] = 0;
	if (*p != '?')
		return 0;
	o = r->qbuf;
	end = r->qbuf + sizeof(r->qbuf) - 1;
	for (q = p + 1; *q && r->nq < NQ && o < end;) {
		r->key[r->nq] = o;
		while (*q && *q != '=' && *q != '&' && o < end)
			*o++ = *q++;
		*o++ = 0;
		r->val[r->nq] = o;
		if (*q == '=')
			for (q++; *q && *q != '&' && o < end; q++) {
				if (*q == '%' && hexv(q[1]) >= 0 && hexv(q[2]) >= 0) {
					*o++ = (char)(hexv(q[1]) * 16 + hexv(q[2]));
					q += 2;
				} else
					*o++ = *q == '+' ? ' ' : *q;
			}
		*o++ = 0;
		r->nq++;
		if (*q == '&')
			q++;
	}
	return 0;
}

/* an Atari path, checked as backupgate checks it: C:\DOCS\X.TXT -> C\DOCS\X.TXT */
static int rel_of(const char *p, char *out, long size)
{
	long n;
	const char *c, *seg;
	if (!p || (n = (long)strlen(p)) < 4 || n + 1 > size || p[1] != ':' || p[2] != '\\')
		return -1;
	if (!((p[0] >= 'A' && p[0] <= 'Z') || (p[0] >= 'a' && p[0] <= 'z')))
		return -1;
	for (seg = c = p + 3;; c++) {
		if (!*c || *c == '\\') {
			long len = c - seg;
			if (!len || (len == 1 && seg[0] == '.') || (len == 2 && seg[0] == '.' && seg[1] == '.'))
				return -1;
			if (!*c)
				break;
			seg = c + 1;
		} else if ((unsigned char)*c < 32 || *c == 127 || *c == '/')
			return -1;
	}
	out[0] = (char)(p[0] & ~0x20);
	strcpy(out + 1, p + 2);
	return 0;
}

static int okname(const char *v)
{
	long n;
	if (!v || !(n = (long)strlen(v)) || n > 32 || v[0] == '.' || v[0] == ' ' || v[n - 1] == ' ')
		return 0;
	for (; *v; v++)
		if ((unsigned char)*v < 32 || strchr("/\\:*?\"<>|\x7f", *v))
			return 0;
	return 1;
}

/* a path in the store, cut at LP (vsnprintf: the store's paths are checked short enough at their start) */
static void fmtp(char *out, const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(out, LP, fmt, ap);
	va_end(ap);
}

static void cat(char *out, const char *a, const char *b)
{
	fmtp(out, "%s\\%s", a, b);
}

/* a whole file of the store (a list, VERSIONS), malloc'ed and NUL-ended; 0 when missing or memory */
static char *load(const char *path, long *len)
{
	FSENT e;
	char *t;
	long r;
	if (fs_stat(path, &e) < 0 || (e.attr & FA_DIR))
		return 0;
	if (!(t = malloc(e.size + 1)))
		return 0;
	r = e.size ? fs_read(path, 0, t, e.size) : 0;
	if (r != e.size) {
		free(t);
		return 0;
	}
	t[r] = 0;
	if (len)
		*len = r;
	return t;
}

/* a small file written whole, beside then in its place (no half-written list after a power cut) */
static int save(const char *path, const char *data, long len)
{
	char tmp[LP];
	long w;
	snprintf(tmp, sizeof(tmp), "%s", path);
	{
		char *dot = strrchr(tmp, '.'), *bs = strrchr(tmp, '\\');
		if (dot && dot > bs)
			*dot = 0;
		if (strlen(tmp) + 4 < sizeof(tmp))
			strcat(tmp, ".$$$");
	}
	w = fs_write(tmp, 0, data, len);
	if (w != len) {
		fs_remove(tmp);
		return -1;
	}
	return fs_replace(tmp, path);
}

static int append(const char *path, const char *data, long len)
{
	FSENT e;
	long at = fs_stat(path, &e) < 0 ? 0 : e.size;
	return fs_write(path, at, data, len) == len ? 0 : -1;
}

static int exists(const char *path)
{
	FSENT e;
	return fs_stat(path, &e) == 0;
}

/* the folder a file needs, made where missing; the last one made remembered (a commit moves many files
   into the same folders) */
static char made[LP];

static int mkdirs(const char *file)
{
	const char *bs = strrchr(file, '\\');
	long n = bs ? bs - file : 0;
	char d[LP];
	if (n && n < (long)sizeof(made) && !strncmp(made, file, n) && !made[n])
		return 0;
	/* most often only the last folder is new: one Dcreate, not one a level (each took an ST 15 ms) */
	if (n > 0 && n < (long)sizeof(d)) {
		memcpy(d, file, n);
		d[n] = 0;
	} else
		d[0] = 0;
	if ((!d[0] || fs_mkdir(d) < 0) && !fs_isdir(d) && fs_mkdirs(file) < 0)
		return -1;
	if (n < (long)sizeof(made)) {
		memcpy(made, file, n);
		made[n] = 0;
	}
	return 0;
}

/* moved where nothing is (looked at, or emptied just before): no Fdelete first */
static int move_new(const char *from, const char *to)
{
	if (mkdirs(to) < 0)
		return -1;
	turn();
	return fs_rename(from, to);
}

/* a folder and everything in it removed */
typedef struct {
	SBUF names;
	long n;
} RMLIST;

static int rm_one(void *u, const FSENT *e)
{
	RMLIST *l = u;
	sb_addc(&l->names, (e->attr & FA_DIR) ? 'd' : 'f');
	sb_adds(&l->names, e->name);
	sb_addc(&l->names, 0);
	l->n++;
	return 0;
}

static void rmtree(const char *dir)
{
	RMLIST l;
	char p[LP];
	const char *s;
	long i;
	sb_init(&l.names);
	l.n = 0;
	if (fs_list(dir, rm_one, &l) == 0)
		for (s = l.names.s, i = 0; s && i < l.n; i++, s += strlen(s) + 1) {
			cat(p, dir, s + 1);
			if (*s == 'd')
				rmtree(p);
			else {
				fs_setattr(p, 0);
				fs_remove(p);
			}
			turn();
		}
	sb_free(&l.names);
	fs_rmdir(dir);
	made[0] = 0;
}

/* ---- the sets: EBACKUP.IDX ---- */

/* the last set found: a backup's puts ask the same set hundreds of times (EBACKUP.IDX read each time took
   four calls to GEMDOS a put) */
static char last_root[160], last_atari[33], last_set[33], last_dir[LP];

/* the set's folder in r->dir; made (and named, 8.3 from the set's name) when make */
static int set_dir(LREQ *r, const char *atari, const char *set, int make)
{
	char idx[LP], *t, *line, name[16];
	long len = 0;
	int tries;
	if (!okname(atari) || !okname(set))
		return -1;
	if (last_dir[0] && !strcmp(last_root, r->root) && !strcmp(last_atari, atari) && !strcmp(last_set, set)) {
		str_copy(r->dir, last_dir, sizeof(r->dir));
		return 0;
	}
	cat(idx, r->root, "EBACKUP.IDX");
	t = load(idx, &len);
	for (line = t; line && *line;) {
		char *nl = strchr(line, '\n'), *a, *s;
		if (nl)
			*nl = 0;
		if ((a = strchr(line, '\t')) && (s = strchr(a + 1, '\t'))) {
			*a++ = 0;
			*s++ = 0;
			if (!strcmp(a, atari) && !strcmp(s, set)) {
				cat(r->dir, r->root, line);
				free(t);
				str_copy(last_root, r->root, sizeof(last_root));
				str_copy(last_atari, atari, sizeof(last_atari));
				str_copy(last_set, set, sizeof(last_set));
				str_copy(last_dir, r->dir, sizeof(last_dir));
				return 0;
			}
		}
		line = nl ? nl + 1 : 0;
	}
	free(t);
	if (!make)
		return 1;
	/* a new set: its name's letters and digits, 8 at most, made unique */
	for (tries = 0; tries < 1000; tries++) {
		long n = 0;
		const char *c;
		for (c = set; *c && n < 8; c++) {
			char ch = *c;
			if (ch >= 'a' && ch <= 'z')
				ch = (char)(ch - 32);
			if ((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_' || ch == '-')
				name[n++] = ch;
		}
		name[n] = 0;
		if (!n)
			strcpy(name, "SET");
		if (tries) {
			char num[8];
			long k = snprintf(num, sizeof(num), "%d", tries);
			if (n + k > 8)
				n = 8 - k;
			name[n] = 0;
			strcat(name, num);
		}
		cat(r->dir, r->root, name);
		if (!fs_isdir(r->dir) && !exists(r->dir))
			break;
	}
	{
		char line2[LP], probe[LP];
		long k = snprintf(line2, sizeof(line2), "%s\t%s\t%s\n", strrchr(r->dir, '\\') + 1, atari, set);
		cat(probe, r->dir, "VERSIONS");
		if (fs_mkdirs(probe) < 0 || append(idx, line2, k) < 0)
			return -1;
	}
	return 0;
}

/* ---- versions ---- */

static int versions(LREQ *r, LVER *v)
{
	char p[LP], *t, *line;
	int n = 0;
	cat(p, r->dir, "VERSIONS");
	t = load(p, 0);
	for (line = t; line && *line && n < MAXV;) {
		char *nl = strchr(line, '\n');
		if (nl)
			*nl = 0;
		{
			char *t2 = line, *e2;
			long k = 0;
			v[n].num = strtol(t2, &e2, 10);
			if (e2 != t2 && *e2 == '\t') {
				for (t2 = e2 + 1; *t2 && *t2 != '\t' && k < (long)sizeof(v[n].name) - 1; t2++)
					v[n].name[k++] = *t2;
				v[n].name[k] = 0;
				if (*t2 == '\t') {
					v[n].files = strtol(t2 + 1, &e2, 10);
					if (*e2 == '\t') {
						v[n].bytes = strtol(e2 + 1, 0, 10);
						if (v[n].num > 0 && k)
							n++;
					}
				}
			}
		}
		line = nl ? nl + 1 : 0;
	}
	free(t);
	return n;
}

static int save_versions(LREQ *r, const LVER *v, int n)
{
	SBUF b;
	char p[LP];
	int i, ok;
	sb_init(&b);
	for (i = 0; i < n; i++)
		sb_printf(&b, "%ld\t%s\t%ld\t%ld\n", v[i].num, v[i].name, v[i].files, v[i].bytes);
	cat(p, r->dir, "VERSIONS");
	ok = save(p, b.s ? b.s : "", b.len);
	sb_free(&b);
	return ok;
}

static void man_path(LREQ *r, long n, char *out)
{
	fmtp(out, "%s\\M\\%08ld.MAN", r->dir, n);
}

static void v_path(LREQ *r, long n, const char *rel, char *out)
{
	if (rel)
		fmtp(out, "%s\\V\\%08ld\\%s", r->dir, n, rel);
	else
		fmtp(out, "%s\\V\\%08ld", r->dir, n);
}

static void sub_path(LREQ *r, const char *sub, const char *rel, char *out)
{
	fmtp(out, "%s\\%s\\%s", r->dir, sub, rel);
}

static int load_man(LREQ *r, long n, MANIFEST *m)
{
	char p[LP], *t;
	long len = 0;
	man_path(r, n, p);
	memset(m, 0, sizeof(*m));
	if (!(t = load(p, &len)))
		return 0;
	return man_parse(m, t, len);
}

/* the version named, or the newest (name 0): its index in v, -1 none */
static int find_version(const LVER *v, int n, const char *name)
{
	int i;
	if (!name || !*name)
		return n - 1;
	for (i = 0; i < n; i++)
		if (!strcmp(v[i].name, name))
			return i;
	return -2;
}

/* ---- the answers ---- */

typedef struct {
	int status;
	SBUF *body;
	long max;
} ANS;

static int say(ANS *a, int status, const char *text)
{
	a->status = status;
	sb_reset(a->body);
	sb_adds(a->body, text);
	return 1;
}

static int finish_commit(LREQ *r, long keep, ANS *a);

/* GET manifest [v] */
static int do_manifest(LREQ *r, ANS *a)
{
	LVER *v = vl_take(VL_REQ);
	int n, i;
	char p[LP], *t;
	long len = 0;
	if (!v)
		return say(a, 500, "not enough memory\n");
	if (set_dir(r, arg(r, "a"), arg(r, "s"), 0) != 0)
		return arg(r, "v") ? say(a, 404, "no such version\n") : say(a, 200, "EBACKUP 1 - 0\n");
	cat(p, r->dir, "COMMIT.NEW");
	if (exists(p) && finish_commit(r, 0, a) != 200)		/* a commit cut short: the newest is that one */
		return 1;
	n = versions(r, v);
	i = find_version(v, n, arg(r, "v"));
	if (i == -1)
		return say(a, 200, "EBACKUP 1 - 0\n");
	if (i < 0)
		return say(a, 404, "no such version\n");
	man_path(r, v[i].num, p);
	turn();
	if (!(t = load(p, &len)))
		return say(a, 500, "a version's list can't be read\n");
	turn();
	a->status = 200;
	sb_reset(a->body);
	sb_add(a->body, t, len);
	free(t);
	return 1;
}

static int do_versions(LREQ *r, ANS *a)
{
	LVER *v = vl_take(VL_REQ);
	int n, i;
	if (!v)
		return say(a, 500, "not enough memory\n");
	a->status = 200;
	sb_reset(a->body);
	if (set_dir(r, arg(r, "a"), arg(r, "s"), 0) != 0)
		return 1;
	n = versions(r, v);
	for (i = n - 1; i >= 0; i--)
		sb_printf(a->body, "%s\t%ld\t%ld\n", v[i].name, v[i].files, v[i].bytes);
	return 1;
}

static int do_history(LREQ *r, ANS *a)
{
	LVER *v = vl_take(VL_REQ);
	int n, i;
	const char *p = arg(r, "p");
	char rel[LP];
	if (!v)
		return say(a, 500, "not enough memory\n");
	if (rel_of(p, rel, sizeof(rel)) < 0)
		return say(a, 400, "a bad path\n");
	a->status = 200;
	sb_reset(a->body);
	if (set_dir(r, arg(r, "a"), arg(r, "s"), 0) != 0)
		return 1;
	n = versions(r, v);
	for (i = n - 1; i >= 0; i--) {
		MANIFEST m;
		MENT *e;
		char pp[LP];
		pp[0] = (char)(p[0] & ~0x20);
		str_copy(pp + 1, p + 1, sizeof(pp) - 1);
		if (!load_man(r, v[i].num, &m))
			continue;
		if ((e = man_find(&m, pp)))
			sb_printf(a->body, "%s\t%ld\t%u\t%u\t%08lx\n", v[i].name, e->size, e->date, e->time, e->crc);
		man_free(&m);
		turn();
	}
	return 1;
}

/* every path any version holds and in how many, sorted by path: the versions' lists merged */
static int do_counts(LREQ *r, ANS *a)
{
	LVER *v = vl_take(VL_REQ);
	MANIFEST *m;
	long *at;
	int n, i, k = 0;
	if (!v)
		return say(a, 500, "not enough memory\n");
	a->status = 200;
	sb_reset(a->body);
	if (set_dir(r, arg(r, "a"), arg(r, "s"), 0) != 0)
		return 1;
	n = versions(r, v);
	if (!n)
		return 1;
	m = calloc(n, sizeof(MANIFEST));
	at = calloc(n, sizeof(long));
	if (!m || !at) {
		free(m);
		free(at);
		return say(a, 500, "not enough memory\n");
	}
	for (i = 0; i < n; i++)
		if (load_man(r, v[i].num, &m[k]))
			k++;
	for (;;) {
		const char *least = 0;
		int c = 0;
		for (i = 0; i < k; i++)
			if (at[i] < m[i].n && (!least || strcmp(m[i].e[at[i]].path, least) < 0))
				least = m[i].e[at[i]].path;
		if (!least)
			break;
		for (i = 0; i < k; i++)
			if (at[i] < m[i].n && !strcmp(m[i].e[at[i]].path, least))
				c++;
		sb_printf(a->body, "%d\t%s\n", c, least);
		{
			const char *was = least;
			for (i = 0; i < k; i++)
				if (at[i] < m[i].n && m[i].e[at[i]].path != was && !strcmp(m[i].e[at[i]].path, was))
					at[i]++;
			for (i = 0; i < k; i++)
				if (at[i] < m[i].n && m[i].e[at[i]].path == was)
					at[i]++;
		}
		if (a->body->len > a->max)
			break;
		turn();
	}
	for (i = 0; i < k; i++)
		man_free(&m[i]);
	free(m);
	free(at);
	return 1;
}

/* where version i's copy of rel is: the first V\j from i on that has it, else LATEST */
static void locate(LREQ *r, const LVER *v, int n, int i, const char *rel, char *out)
{
	int j;
	for (j = i; j < n - 1; j++) {
		v_path(r, v[j].num, rel, out);
		if (exists(out))
			return;
	}
	sub_path(r, "LATEST", rel, out);
}

static int do_file(LREQ *r, const HTTPREQ *q, ANS *a, HTTPRESP *rs)
{
	LVER *v = vl_take(VL_REQ);
	int n, i;
	char rel[LP], path[LP];
	FSENT e;
	long from = q->range_from, to = q->range_to, got;
	if (!v)
		return say(a, 500, "not enough memory\n");
	if (rel_of(arg(r, "p"), rel, sizeof(rel)) < 0)
		return say(a, 400, "a bad path\n");
	if (set_dir(r, arg(r, "a"), arg(r, "s"), 0) != 0)
		return say(a, 404, "no such set\n");
	n = versions(r, v);
	if ((i = find_version(v, n, arg(r, "v"))) < 0)
		return say(a, 404, "no such version\n");
	locate(r, v, n, i, rel, path);
	if (fs_stat(path, &e) < 0)
		return say(a, 404, "no such file\n");
	if (!from && !to)
		to = e.size - 1;
	if (to < 0 || to >= e.size)
		to = e.size - 1;
	if (from > to && e.size)
		return say(a, 416, "out of range\n");
	sb_reset(a->body);
	if (!sb_reserve(a->body, (e.size ? to - from + 1 : 0) + 1))
		return say(a, 500, "not enough memory\n");
	got = e.size ? fs_read(path, from, a->body->s, to - from + 1) : 0;
	if (got != (e.size ? to - from + 1 : 0))
		return say(a, 500, "the file can't be read\n");
	a->body->len = got;
	a->body->s[got] = 0;
	a->status = (q->range_from || q->range_to) ? 206 : 200;
	rs->ranged = a->status == 206;
	rs->range_first = from;
	rs->range_last = to;
	rs->range_total = e.size;
	return 1;
}

static int do_sets(LREQ *r, ANS *a)
{
	char idx[LP], *t, *line;
	const char *atari = arg(r, "a");
	a->status = 200;
	sb_reset(a->body);
	cat(idx, r->root, "EBACKUP.IDX");
	t = load(idx, 0);
	for (line = t; line && *line;) {
		char *nl = strchr(line, '\n'), *at, *s;
		if (nl)
			*nl = 0;
		if ((at = strchr(line, '\t')) && (s = strchr(at + 1, '\t'))) {
			LVER *v = vl_take(VL_REQ);
			int n;
			if (!v)
				break;
			*at++ = 0;
			*s++ = 0;
			if (atari && !strcmp(at, atari)) {
				cat(r->dir, r->root, line);
				if ((n = versions(r, v)) > 0)
					sb_printf(a->body, "%s\t%d\t%s\t%ld\t%ld\n", s, n, v[n - 1].name, v[n - 1].files,
						  v[n - 1].bytes);
			}
		}
		line = nl ? nl + 1 : 0;
	}
	free(t);
	return 1;
}

/* ---- a backup ---- */

/* the files a backup has safe, their SAFE.NEW lines kept here and written a batch at a time (an open a file
   took an 8 MHz ST a good part of a put's turn); written before anything reads SAFE.NEW, and when another
   set's backup begins. Lost in a power cut, they cost only those files sent again */
static SBUF pend;
static char pend_dir[LP];
/* where the file being put has got to, so a put needs no look at the disk (a stop and a go-on: looked at) */
static char at_path[LP];
static long at_off = -1;

static int flush_safe(void)
{
	char p[LP];
	int bad = 0;
	if (pend.len && pend_dir[0]) {
		cat(p, pend_dir, "SAFE.NEW");
		bad = append(p, pend.s, pend.len) < 0;
	}
	sb_reset(&pend);
	return bad ? -1 : 0;
}

static int do_begin(LREQ *r, ANS *a)
{
	char p[LP], *t;
	long len = 0;
	if (set_dir(r, arg(r, "a"), arg(r, "s"), 1) != 0)
		return say(a, 500, "the folder can't be written\n");
	flush_safe();
	str_copy(pend_dir, r->dir, sizeof(pend_dir));
	at_off = -1;
	cat(p, r->dir, "COMMIT.NEW");
	if (exists(p) && finish_commit(r, 0, a) != 200)		/* a commit cut short: finished first */
		return 1;
	turn();
	cat(p, r->dir, "NEW");
	if (!fs_isdir(p) && fs_mkdir(p) < 0) {
		cat(p, p, "X");
		if (fs_mkdirs(p) < 0)
			return say(a, 500, "the folder can't be written\n");
	}
	turn();
	cat(p, r->dir, "SAFE.NEW");
	t = load(p, &len);
	a->status = 200;
	sb_reset(a->body);
	sb_printf(a->body, "EBACKUP 1 partial %ld\n", 0L);
	if (t)
		sb_add(a->body, t, len);
	free(t);
	return 1;
}

/* what a backup cut short has safe, for Compare (an identical file is Same, decided 14 Dec 2026): begin's list with
   nothing begun or made, empty for a set with none */
static int do_partial(LREQ *r, ANS *a)
{
	char p[LP], *t = 0;
	long len = 0;
	if (set_dir(r, arg(r, "a"), arg(r, "s"), 0) == 0) {
		if (pend_dir[0] && !strcmp(pend_dir, r->dir))
			flush_safe();
		cat(p, r->dir, "SAFE.NEW");
		t = load(p, &len);
	}
	a->status = 200;
	sb_reset(a->body);
	sb_printf(a->body, "EBACKUP 1 partial %ld\n", 0L);
	if (t)
		sb_add(a->body, t, len);
	free(t);
	return 1;
}

static int do_put(LREQ *r, const HTTPREQ *q, ANS *a)
{
	char rel[LP], dest[LP], line[LP + 80];
	long off = qnum(r, "off", -1), size = qnum(r, "size", -1), have = 0, w, blen = q->post_len;
	FSENT e;
	const char *crc = arg(r, "crc");
	if (rel_of(arg(r, "p"), rel, sizeof(rel)) < 0 || off < 0 || size < 0)
		return say(a, 400, "a bad request\n");
	if (set_dir(r, arg(r, "a"), arg(r, "s"), 0) != 0)
		return say(a, 409, "no backup begun\n");
	if (off + blen > size)
		return say(a, 400, "more than the file's size\n");
	sub_path(r, "NEW", rel, dest);
	if (off && at_off == off && !strcmp(at_path, dest))
		have = off;			/* the piece after the last one put */
	else if (off && fs_stat(dest, &e) == 0)
		have = e.size;
	else if (!off && fs_stat(dest, &e) == 0)
		have = e.size;
	if (off == 0 && have) {
		fs_remove(dest);
		have = 0;
	}
	if (off != have) {
		char t[24];
		snprintf(t, sizeof(t), "at %ld\n", have);
		return say(a, 409, t);
	}
	if (mkdirs(dest) < 0)
		return say(a, 500, "the folder can't be written\n");
	if (off + blen >= size)
		w = fs_write_dated(dest, off, blen ? q->post : "", blen, (unsigned short)qnum(r, "date", 0),
				   (unsigned short)qnum(r, "time", 0));
	else
		w = fs_write(dest, off, blen ? q->post : "", blen);
	at_off = -1;
	if (w != blen) {
		fs_remove(dest);
		return say(a, w >= 0 ? 507 : 500, w >= 0 ? "the disk is full\n" : "the disk refused a write\n");
	}
	/* the CRC is the reader's (xfer.c takes it as it reads, from the same bytes): no second one here */
	if (off + blen < size) {
		char t[32];
		int k;
		str_copy(at_path, dest, sizeof(at_path));
		at_off = off + blen;
		strcpy(t, "at ");
		k = 3 + dec(t + 3, (unsigned long)(off + blen));
		t[k++] = '\n';
		t[k] = 0;
		return say(a, 200, t);
	}
	if (!crc) {
		fs_remove(dest);
		return say(a, 400, "the last piece needs the file's crc\n");
	}
	{
		if (strcmp(pend_dir, r->dir)) {
			flush_safe();
			str_copy(pend_dir, r->dir, sizeof(pend_dir));
		}
		line[0] = rel[0];
		str_copy(line + 1, arg(r, "p") + 1, sizeof(line) - 1);
		put_line(&pend, size, (unsigned)qnum(r, "date", 0), (unsigned)qnum(r, "time", 0),
			 (unsigned)(qnum(r, "attr", 0) & ~0x20), fhex(crc), line);
		if (pend.len >= 2048 && flush_safe() < 0)
			return say(a, 507, "the disk is full\n");
	}
	return say(a, 200, "safe\n");
}

static int do_list(LREQ *r, const HTTPREQ *q, ANS *a)
{
	char p[LP];
	long blen = q->post_len, w;
	if (flush_safe() < 0)
		return say(a, 507, "the disk is full\n");
	if (set_dir(r, arg(r, "a"), arg(r, "s"), 0) != 0)
		return say(a, 409, "no backup begun\n");
	cat(p, r->dir, "LIST.NEW");
	if (qnum(r, "first", 0) == 1 || !exists(p))
		w = fs_write(p, 0, blen ? q->post : "", blen);
	else {
		FSENT e;
		fs_stat(p, &e);
		w = fs_write(p, e.size, blen ? q->post : "", blen);
	}
	if (w != blen)
		return say(a, 507, "the disk is full\n");
	return say(a, 200, "ok\n");
}

typedef struct {
	const char *path;
	long size;
	unsigned short date, time;
	unsigned char attr;
	unsigned long crc;
} NENT;

/* by path, a merge a pass (qsort gives no turns: 300 files took an 8 MHz ST 345 ms) */
static int msort(NENT *e, long n)
{
	NENT *t = malloc((n ? n : 1) * sizeof(NENT)), *src = e, *dst = t, *x;
	long w, i;
	if (!t)
		return -1;
	for (w = 1; w < n; w <<= 1) {
		for (i = 0; i < n; i += 2 * w) {
			long a = i, am = i + w < n ? i + w : n, b = am, bm = i + 2 * w < n ? i + 2 * w : n, k = i;
			while (a < am && b < bm)
				dst[k++] = strcmp(src[a].path, src[b].path) <= 0 ? src[a++] : src[b++];
			while (a < am)
				dst[k++] = src[a++];
			while (b < bm)
				dst[k++] = src[b++];
			turn();
		}
		x = src;
		src = dst;
		dst = x;
	}
	if (src != e)
		memcpy(e, src, n * sizeof(NENT));
	free(t);
	return 0;
}

/* a version's name: the clock's, after the newest */
static void new_name(const LVER *v, int n, char *out)
{
	PFTIME t;
	pf_now(&t);
	snprintf(out, 24, "%04u-%02u-%02u_%02u%02u%02u", (unsigned)t.year % 10000u, (unsigned)t.mon % 100u,
		 (unsigned)t.day % 100u, (unsigned)t.hour % 100u, (unsigned)t.min % 100u, (unsigned)t.sec % 100u);
	if (n && strcmp(out, v[n - 1].name) <= 0) {
		int k = 1;
		char base[24];
		str_copy(base, v[n - 1].name, 18);
		if (strlen(v[n - 1].name) > 17)
			k = atoi(v[n - 1].name + 18) + 1;
		snprintf(out, 24, "%.17s-%03u", base, (unsigned)(k > 999 ? 999 : k));
	}
}

/* the new version's files moved into place: each one sent goes to LATEST, the copy it replaces (and each
   file gone from the Atari) to V\N, the version before. Done again after a power cut, it does what is
   left: a file already moved is found where it went */
/* the tests' power cut: apply stops after this many files moved (0: never) */
int lg_test_cut;
static int cut;

static void apply(LREQ *r, MANIFEST *nm, MANIFEST *om, long prev, MANIFEST *safe)
{
	char rel[LP], src[LP], lat[LP], old[LP];
	long i;
	for (i = 0; i < nm->n; i++) {
		MENT *e = &nm->e[i], *s;
		turn();
		if (safe && (!(s = man_find(safe, e->path)) || s->size != e->size || s->date != e->date ||
			     s->time != e->time))
			continue;
		if (rel_of(e->path, rel, sizeof(rel)) < 0)
			continue;
		sub_path(r, "NEW", rel, src);
		if (!exists(src))
			continue;
		sub_path(r, "LATEST", rel, lat);
		if (om && man_find(om, e->path) && prev) {
			v_path(r, prev, rel, old);
			if (!exists(old)) {
				turn();
				if (move_new(lat, old) < 0 && exists(lat)) {
					cut = 2;	/* the old copy can't go (a full disk): stopped, done again next time */
					return;
				}
			} else
				fs_remove(lat);
			turn();
		} else {
			fs_remove(lat);
			turn();
		}
		if (move_new(src, lat) < 0) {
			cut = 2;
			return;
		}
		turn();
		if (lg_test_cut && !--lg_test_cut) {
			cut = 1;
			return;
		}
	}
	for (i = 0; om && i < om->n; i++) {
		MENT *e = &om->e[i];
		turn();
		if (man_find(nm, e->path) || rel_of(e->path, rel, sizeof(rel)) < 0)
			continue;
		sub_path(r, "LATEST", rel, lat);
		if (!exists(lat))
			continue;
		v_path(r, prev, rel, old);
		turn();
		if (exists(old))
			fs_remove(lat);
		else if (move_new(lat, old) < 0) {
			cut = 2;
			return;
		}
		turn();
	}
}

/* COMMIT.NEW made the newest version: its files moved, its list in M, VERSIONS, the backup's leftovers
   gone, the oldest versions beyond keep (0: as they are) removed */
static int finish_commit(LREQ *r, long keep, ANS *a)
{
	char jp[LP], mp[LP], p[LP];
	LVER *v = vl_take(VL_COMMIT);
	MANIFEST nm, om, safe;
	int n, have_old = 0, recorded;
	long len = 0, prev, files = 0, bytes = 0, i;
	char *t;
	if (!v)
		return say(a, 500, "not enough memory\n"), 500;
	cat(jp, r->dir, "COMMIT.NEW");
	if (!(t = load(jp, &len)) || !man_parse(&nm, t, len))
		return say(a, 500, "the new version's list can't be read\n"), 500;
	n = versions(r, v);
	recorded = n && !strcmp(v[n - 1].name, nm.version);
	prev = recorded ? (n > 1 ? v[n - 2].num : 0) : (n ? v[n - 1].num : 0);
	for (i = 0; i < nm.n; i++) {
		files++;
		bytes += nm.e[i].size;
	}
	if (!recorded) {
		memset(&om, 0, sizeof(om));
		memset(&safe, 0, sizeof(safe));
		if (prev)
			have_old = load_man(r, prev, &om);
		{
			/* SAFE.NEW, when this is the commit itself (not one finished after a power cut): no look at
			   each file to see whether it was sent */
			char *st;
			long sl = 0;
			cat(p, r->dir, "SAFE.NEW");
			if (keep && (st = load(p, &sl))) {
				SBUF b;
				sb_init(&b);
				sb_adds(&b, "EBACKUP 1 partial 0\n");
				sb_add(&b, st, sl);
				free(st);
				sl = b.len;
				if (!man_parse(&safe, sb_steal(&b), sl))
					memset(&safe, 0, sizeof(safe));
				sb_free(&b);
			}
		}
		cut = 0;
		apply(r, &nm, have_old ? &om : 0, prev, keep ? &safe : 0);
		man_free(&om);
		man_free(&safe);
		if (cut) {
			man_free(&nm);
			if (cut == 2)
				return say(a, 507, "the disk is full\n"), 507;
			return say(a, 500, "cut short\n"), 500;
		}
		if (n >= MAXV)
			n = MAXV - 1;
		v[n].num = n ? v[n - 1].num + 1 : 1;
		str_copy(v[n].name, nm.version, sizeof(v[n].name));
		v[n].files = files;
		v[n].bytes = bytes;
		n++;
		if (save_versions(r, v, n) < 0) {
			man_free(&nm);
			return say(a, 507, "the disk is full\n"), 507;
		}
	}
	man_path(r, v[n - 1].num, mp);
	mkdirs(mp);
	fs_replace(jp, mp);
	cat(p, r->dir, "SAFE.NEW");
	fs_remove(p);
	cat(p, r->dir, "LIST.NEW");
	fs_remove(p);
	cat(p, r->dir, "NEW");
	rmtree(p);
	/* the oldest beyond keep: VERSIONS first, then their files (a cut here leaves only files no list names) */
	if (keep > 0 && n > keep) {
		int gone = n - (int)keep, k;
		LVER *old = vl_take(VL_OLD);
		if (!old)
			return say(a, 500, "not enough memory\n"), 500;
		memcpy(old, v, gone * sizeof(LVER));
		memmove(v, v + gone, (n - gone) * sizeof(LVER));
		if (save_versions(r, v, n - gone) == 0)
			for (k = 0; k < gone; k++) {
				v_path(r, old[k].num, 0, p);
				rmtree(p);
				man_path(r, old[k].num, p);
				fs_remove(p);
			}
		n -= gone;
	}
	a->status = 200;
	sb_reset(a->body);
	sb_printf(a->body, "%s\t%ld\t%ld\n", nm.version, files, bytes);
	man_free(&nm);
	return 200;
}

static int do_commit(LREQ *r, ANS *a)
{
	char p[LP], *lt, *st, *line;
	long keep = qnum(r, "keep", 0), ll = 0, sl = 0, nn = 0, cap = 0, i;
	LVER *v = vl_take(VL_REQ);
	int n;
	MANIFEST before, safe;
	NENT *ne = 0;
	SBUF miss, out;
	if (!v)
		return say(a, 500, "not enough memory\n");
	if (keep < 1 || keep > 99)
		return say(a, 400, "keep out of range\n");
	if (flush_safe() < 0)
		return say(a, 507, "the disk is full\n");
	if (set_dir(r, arg(r, "a"), arg(r, "s"), 0) != 0)
		return say(a, 409, "no backup begun\n");
	cat(p, r->dir, "LIST.NEW");
	if (!(lt = load(p, &ll)))
		lt = str_ndup("", 0);
	n = versions(r, v);
	memset(&before, 0, sizeof(before));
	memset(&safe, 0, sizeof(safe));
	if (n)
		load_man(r, v[n - 1].num, &before);
	cat(p, r->dir, "SAFE.NEW");
	if ((st = load(p, &sl))) {
		SBUF b;
		sb_init(&b);
		sb_adds(&b, "EBACKUP 1 partial 0\n");
		sb_add(&b, st, sl);
		free(st);
		sl = b.len;
		if (!man_parse(&safe, sb_steal(&b), sl))
			memset(&safe, 0, sizeof(safe));
		sb_free(&b);
	}
	sb_init(&miss);
	sb_init(&out);
	/* each file on the Atari now: sent in this backup, or as it was in the version before */
	for (line = lt; line && *line;) {
		char *nl = strchr(line, '\n'), *f[5], *c = line;
		int k;
		NENT x;
		MENT *m;
		if (nl)
			*nl = 0;
		for (k = 0; k < 4 && c; k++) {
			f[k] = c;
			if ((c = strchr(c, '\t')))
				*c++ = 0;
		}
		line = nl ? nl + 1 : 0;
		if (k < 4 || !c || !*c)
			continue;
		x.path = c;
		x.size = fnum(f[0]);
		x.date = (unsigned short)fnum(f[1]);
		x.time = (unsigned short)fnum(f[2]);
		x.attr = (unsigned char)(fnum(f[3]) & ~0x20);
		turn();
		if ((m = man_find(&safe, c)) && m->size == x.size && m->date == x.date && m->time == x.time)
			x.crc = m->crc;
		else if ((m = man_find(&before, c)) && m->size == x.size && m->date == x.date && m->time == x.time)
			x.crc = m->crc;
		else {
			sb_adds(&miss, c);
			sb_addc(&miss, '\n');
			continue;
		}
		if (nn == cap) {
			NENT *g = realloc(ne, (cap = cap ? cap * 2 : 256) * sizeof(NENT));
			if (!g) {
				free(ne);
				ne = 0;
				break;
			}
			ne = g;
		}
		ne[nn++] = x;
	}
	if (miss.len) {
		long count = 0;
		for (i = 0; i < miss.len; i++)
			count += miss.s[i] == '\n';
		a->status = 409;
		sb_reset(a->body);
		sb_printf(a->body, "missing %ld\n", count);
		sb_add(a->body, miss.s, miss.len);
		goto done;
	}
	if (cap && !ne) {
		say(a, 500, "not enough memory\n");
		goto done;
	}
	if (msort(ne, nn) < 0) {
		say(a, 500, "not enough memory\n");
		goto done;
	}
	{
		char name[24];
		new_name(v, n, name);
		sb_printf(&out, "EBACKUP 1 %s %ld\n", name, nn);
	}
	sb_room(&out, nn * 48);
	for (i = 0; i < nn; i++) {
		put_line(&out, ne[i].size, ne[i].date, ne[i].time, ne[i].attr, ne[i].crc, ne[i].path);
		turn();
	}
	/* the journal first: from here a cut is finished at the next begin */
	cat(p, r->dir, "COMMIT.NEW");
	if (save(p, out.s, out.len) < 0) {
		say(a, 507, "the disk is full\n");
		goto done;
	}
	man_free(&before);
	man_free(&safe);
	free(ne);
	ne = 0;
	free(lt);
	lt = 0;
	finish_commit(r, keep, a);
done:
	sb_free(&miss);
	sb_free(&out);
	man_free(&before);
	man_free(&safe);
	free(ne);
	free(lt);
	return 1;
}

static int do_abort(LREQ *r, ANS *a)
{
	char p[LP];
	sb_reset(&pend);
	at_off = -1;
	if (set_dir(r, arg(r, "a"), arg(r, "s"), 0) == 0) {
		cat(p, r->dir, "NEW");
		rmtree(p);
		cat(p, r->dir, "SAFE.NEW");
		fs_remove(p);
		cat(p, r->dir, "LIST.NEW");
		fs_remove(p);
	}
	return say(a, 200, "ok\n");
}

int lg_request(const HTTPREQ *q, SBUF *body, long max, HTTPRESP *rs, char *err, int errlen)
{
	static LREQ r;
	ANS a;
	memset(rs, 0, sizeof(*rs));
	rs->rate_left = rs->range_first = rs->range_last = rs->range_total = -1;
	if (parse(&r, q->url) < 0) {
		str_copy(err, "not a folder", errlen);
		return 0;
	}
	/* the folder chosen must be there: a drive gone, a card out */
	if (strcmp(r.verb, "put") && strcmp(r.verb, "list"))
		made[0] = 0;
	/* (a put or a list comes after its backup's begin, which looked) */
	if (strcmp(r.verb, "put") && strcmp(r.verb, "list") && !fs_isdir(r.root)) {
		last_dir[0] = 0;
		snprintf(err, errlen, "%s\\ can't be reached", r.root);
		return 0;
	}
	turn_at = pf_ms();
	man_turn = turn;
	a.body = body;
	a.max = max;
	a.status = 404;
	if (!strcmp(r.verb, "") || !strcmp(r.verb, "/"))
		say(&a, 200, "backupgate local\n");
	else if (!strcmp(r.verb, "manifest"))
		do_manifest(&r, &a);
	else if (!strcmp(r.verb, "versions"))
		do_versions(&r, &a);
	else if (!strcmp(r.verb, "history"))
		do_history(&r, &a);
	else if (!strcmp(r.verb, "counts"))
		do_counts(&r, &a);
	else if (!strcmp(r.verb, "file"))
		do_file(&r, q, &a, rs);
	else if (!strcmp(r.verb, "sets"))
		do_sets(&r, &a);
	else if (!strcmp(r.verb, "partial"))
		do_partial(&r, &a);
	else if (!strcmp(r.verb, "begin"))
		do_begin(&r, &a);
	else if (!strcmp(r.verb, "put"))
		do_put(&r, q, &a);
	else if (!strcmp(r.verb, "list"))
		do_list(&r, q, &a);
	else if (!strcmp(r.verb, "commit"))
		do_commit(&r, &a);
	else if (!strcmp(r.verb, "abort"))
		do_abort(&r, &a);
	else
		say(&a, 404, "no such request\n");
	vl_free();
	rs->status = a.status;
	man_turn = 0;
	return 1;
}

int gate_request(const HTTPREQ *q, SBUF *body, long max, HTTPRESP *rs, char *err, int errlen)
{
	if (lg_is_local(q->url))
		return lg_request(q, body, max, rs, err, errlen);
	return http_request(q, body, max, rs, err, errlen);
}
