/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * itest.c - the backup engine (src/xfer.c) against a real backupgate
 * (tests/itest.py starts it on a store of its own and gives its port and
 * store), over the tests' file system (fakefs.c), so the archive bits and a
 * file changing while it is read are the test's to set:
 *
 *   itest PORT STORE
 *   itest local		the same against a folder on a drive (src/localgate.c, decided 9 Dec 2026),
 *				E:\BACKUP in the tests' file system
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "xfer.h"
#include "restore.h"
#include "manifest.h"
#include "http.h"
#include "conn.h"
#include "localgate.h"
#include "fakefs.h"
#include "util.h"

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static unsigned short port;
static const char *store;
static const char *gate = "127.0.0.1";	/* or the folder's base, local */
static int local;
extern int lg_test_cut;

/* a request's url: the Gateway's or the folder's */
static void url_of(char *url, long size, const char *what)
{
	if (local)
		snprintf(url, size, "%s/v1/%s", gate, what);
	else
		snprintf(url, size, "http://127.0.0.1:%u/v1/%s", port, what);
}

static int get(const char *url, SBUF *body, HTTPRESP *rs)
{
	HTTPREQ q;
	char err[100];
	memset(&q, 0, sizeof(q));
	q.url = url;
	q.flags = HTTP_ANY;
	return gate_request(&q, body, 1L << 20, rs, err, sizeof(err));
}
static const char *roots[] = { "C:\\DOCS", "C:\\*.ACC" };
static SCANSET walk = { roots, 2, "*.BAK", 1, 0 };
static long read_step;			/* the next backups' read_step (0: a piece a step) */

/* a backup run to its end (or stop_after steps): its result, b kept for the checks */
static int backup(BACKUP *b, const char *set, short clearbit, long piece, int stop_after)
{
	int r, steps = 0;
	CHECK(bk_begin(b, gate, port, "Falcon", set, &walk, 3, clearbit, piece) == 0);
	b->read_step = read_step;
	while ((r = bk_step(b)) > 0)
		if (++steps == stop_after)
			return 2;
	if (r < 0)
		printf("  (failed: error %d, status %d, %s)\n", b->error, b->status, b->why);
	if (getenv("ITEST_V"))
		printf("  %s: r=%d sent %ld left out %ld new %ld changed %ld same %ld deleted %ld rounds %d steps %d\n", set, r,
		       b->files_sent, b->files_left_out, b->scan.count[1], b->scan.count[2], b->scan.count[0],
		       b->scan.count[3], b->rounds, steps);
	return r;
}

static int same_bytes(const char *set, const char *version, const char *path)
{
	char url[600];
	SBUF body;
	HTTPRESP rs;
	char err[100];
	FAKEFILE *f = fake_find(path);
	long i;
	int ok;
	url_of(url, sizeof(url), "file");
	url_add(url, sizeof(url), "a", "Falcon");
	url_add(url, sizeof(url), "s", set);
	url_add(url, sizeof(url), "v", version);
	url_add(url, sizeof(url), "p", path);
	sb_init(&body);
	(void)err;
	ok = get(url, &body, &rs) && rs.status == 200 &&
	     f && body.len == f->size;
	for (i = 0; ok && i < body.len; i++)
		ok = (unsigned char)body.s[i] == fake_byte(f, i);
	sb_free(&body);
	return ok;
}

/* a version's files restored: under to (0: each to its place), asking with answer (0: no asking) */
static int restore(RESTORE *r, const char *set, const char *version, const char *only, const char *to, int answer,
		   long piece)
{
	char url[600], err[100], dest[300];
	SBUF body;
	HTTPRESP rs;
	MANIFEST m;
	long i;
	int res, asks = 0;
	url_of(url, sizeof(url), "manifest");
	url_add(url, sizeof(url), "a", "Falcon");
	url_add(url, sizeof(url), "s", set);
	url_add(url, sizeof(url), "v", version);
	sb_init(&body);
	(void)err;
	if (!get(url, &body, &rs) || rs.status != 200)
		return sb_free(&body), -9;
	if (!man_parse(&m, body.s, body.len))
		return -9;
	CHECK(rs_begin(r, gate, port, "Falcon", set, version, answer != 0, piece) == 0);
	for (i = 0; i < m.n; i++) {
		const MENT *e = &m.e[i];
		if (only && strncmp(e->path, only, strlen(only)))
			continue;
		if (to)
			snprintf(dest, sizeof(dest), "%s%s", to, e->path + 2);	/* C:\DOCS\X -> D:\R\DOCS\X */
		else
			snprintf(dest, sizeof(dest), "%s", e->path);
		CHECK(rs_add(r, e->path, dest, e->size, e->date, e->time, e->attr, e->crc) == 0);
	}
	man_free(&m);
	while ((res = rs_step(r)) > 0)
		if (res == 2) {
			asks++;
			rs_answer(r, answer);
		}
	if (getenv("ITEST_V"))
		printf("  restore %s: r=%d done %ld skipped %ld asked %d error %d %s\n", set, res, r->files_done,
		       r->files_skipped, asks, r->error, r->why);
	return res < 0 ? res : asks;
}

/* the fake file at path holds what made holds (a file made from its own path, as the backup read it) */
static int same_file(const char *path, const char *made, long size)
{
	FAKEFILE *f = fake_find(path), *g = fake_find(made);
	long i;
	if (!f || !g || f->size != size)
		return 0;
	for (i = 0; i < size; i++)
		if (fake_at(f, i) != fake_byte(g, i))
			return 0;
	return 1;
}

static void files(void)
{
	if (local) {
		int i;
		for (i = fake_n - 1; i >= 0; i--)
			if (fake_fs[i].path[0] != 'E')
				fs_remove(fake_fs[i].path);
	} else
		fake_clear();
	fake_add("C:\\DOCS", 0, 0, 0, FA_DIR);
	fake_add("C:\\DOCS\\BUDGET.XLS", 100000, 0x5588, 0x9000, FA_ARCH);	/* 13 pieces of 8 KB */
	fake_add("C:\\DOCS\\NOTES.DOC", 12000, 0x5582, 0x1000, FA_ARCH);
	fake_add("C:\\DOCS\\EMPTY.TXT", 0, 0x5582, 0x1000, FA_ARCH);
	fake_add("C:\\DOCS\\OLD.BAK", 50, 0x5582, 0x1000, FA_ARCH);		/* left out */
	fake_add("C:\\DOCS\\SUB", 0, 0, 0, FA_DIR);
	fake_add("C:\\DOCS\\SUB\\L\x82TTRE.TXT", 300, 0x5582, 0x1000, FA_ARCH | FA_RDONLY);
	fake_add("C:\\EMAIL.ACC", 4000, 0x5582, 0x1000, FA_ARCH);
	fake_add("C:\\NOT.PRG", 4000, 0x5582, 0x1000, FA_ARCH);
}

/* a version's file, its size (-1 none) and whether its bytes are the ones made from made's path */
static long sized(const char *set, const char *version, const char *path, const char *made, int *same)
{
	char url[600];
	SBUF body;
	HTTPRESP rs;
	long n = -1, i;
	url_of(url, sizeof(url), "file");
	url_add(url, sizeof(url), "a", "Falcon");
	url_add(url, sizeof(url), "s", set);
	url_add(url, sizeof(url), "v", version);
	url_add(url, sizeof(url), "p", path);
	sb_init(&body);
	if (get(url, &body, &rs) && rs.status == 200)
		n = body.len;
	if (same) {
		FAKEFILE g;
		memset(&g, 0, sizeof(g));
		strcpy(g.path, made);
		*same = n >= 0;
		for (i = 0; *same && i < n; i++)
			*same = (unsigned char)body.s[i] == fake_byte(&g, i);
	}
	sb_free(&body);
	return n;
}

static int count_under(const char *prefix)
{
	int i, n = 0;
	for (i = 0; i < fake_n; i++)
		if (!strncmp(fake_fs[i].path, prefix, strlen(prefix)) && !(fake_fs[i].attr & FA_DIR))
			n++;
	return n;
}

/* a drive's store alone: the newest as plain files, older versions as the copies changed, a commit cut short */
static void local_only(void)
{
	BACKUP b;
	char v1[24], v2[24], v3[24];
	int same;
	/* 12. three versions: NOTES.DOC changed in the second, EMAIL.ACC gone in the third */
	files();
	CHECK(backup(&b, "Older", 1, 8192, 0) == 0);
	strcpy(v1, b.version);
	bk_free(&b);
	CHECK(fake_find("E:\\BACKUP\\OLDER\\LATEST\\C\\DOCS\\BUDGET.XLS") != 0);	/* plain files, to open */
	CHECK(fake_find("E:\\BACKUP\\OLDER\\LATEST\\C\\DOCS\\BUDGET.XLS")->date == 0x5588);
	CHECK(fake_find("E:\\BACKUP\\OLDER\\M\\00000001.MAN") != 0);
	fake_find("C:\\DOCS\\NOTES.DOC")->size = 13000;
	fake_find("C:\\DOCS\\NOTES.DOC")->attr |= FA_ARCH;
	CHECK(backup(&b, "Older", 1, 8192, 0) == 0 && b.files_sent == 1);
	strcpy(v2, b.version);
	bk_free(&b);
	CHECK(fake_find("E:\\BACKUP\\OLDER\\V\\00000001\\C\\DOCS\\NOTES.DOC") != 0);	/* the old copy, moved */
	CHECK(count_under("E:\\BACKUP\\OLDER\\V\\00000001\\") == 1);			/* and nothing else */
	fake_find("C:\\EMAIL.ACC")->path[0] = 'X';
	CHECK(backup(&b, "Older", 1, 8192, 0) == 0 && b.files_sent == 0 && b.scan.count[SM_DELETED] == 1);
	strcpy(v3, b.version);
	bk_free(&b);
	CHECK(!fake_find("E:\\BACKUP\\OLDER\\LATEST\\C\\EMAIL.ACC"));
	CHECK(fake_find("E:\\BACKUP\\OLDER\\V\\00000002\\C\\EMAIL.ACC") != 0);
	CHECK(!fake_find("E:\\BACKUP\\OLDER\\NEW"));					/* the backup's leftovers gone */
	/* each version's files, as they were */
	CHECK(sized("Older", v1, "C:\\DOCS\\NOTES.DOC", "C:\\DOCS\\NOTES.DOC", &same) == 12000 && same);
	CHECK(sized("Older", v2, "C:\\DOCS\\NOTES.DOC", "C:\\DOCS\\NOTES.DOC", &same) == 13000 && same);
	CHECK(sized("Older", v3, "C:\\DOCS\\NOTES.DOC", "C:\\DOCS\\NOTES.DOC", &same) == 13000 && same);
	CHECK(sized("Older", v1, "C:\\EMAIL.ACC", "C:\\EMAIL.ACC", &same) == 4000 && same);
	CHECK(sized("Older", v2, "C:\\EMAIL.ACC", "C:\\EMAIL.ACC", &same) == 4000 && same);
	CHECK(sized("Older", v3, "C:\\EMAIL.ACC", "C:\\EMAIL.ACC", 0) == -1);
	CHECK(sized("Older", v1, "C:\\DOCS\\BUDGET.XLS", "C:\\DOCS\\BUDGET.XLS", &same) == 100000 && same);
	/* a piece of an older one (Restore's Range) */
	{
		char url[600];
		SBUF body;
		HTTPRESP rs;
		HTTPREQ q;
		char err[100];
		url_of(url, sizeof(url), "file");
		url_add(url, sizeof(url), "a", "Falcon");
		url_add(url, sizeof(url), "s", "Older");
		url_add(url, sizeof(url), "v", v1);
		url_add(url, sizeof(url), "p", "C:\\DOCS\\NOTES.DOC");
		memset(&q, 0, sizeof(q));
		q.url = url;
		q.range_from = 100;
		q.range_to = 199;
		sb_init(&body);
		CHECK(gate_request(&q, &body, 1 << 20, &rs, err, sizeof(err)) && rs.status == 206 && body.len == 100);
		sb_free(&body);
		/* history and counts, as backupgate gives them */
		url_of(url, sizeof(url), "history");
		url_add(url, sizeof(url), "a", "Falcon");
		url_add(url, sizeof(url), "s", "Older");
		url_add(url, sizeof(url), "p", "C:\\EMAIL.ACC");
		sb_init(&body);
		CHECK(get(url, &body, &rs) && rs.status == 200 && body.s && !strncmp(body.s, v2, strlen(v2)) &&
		      strstr(body.s, v1) && !strstr(body.s, v3));
		sb_free(&body);
		url_of(url, sizeof(url), "counts");
		url_add(url, sizeof(url), "a", "Falcon");
		url_add(url, sizeof(url), "s", "Older");
		sb_init(&body);
		CHECK(get(url, &body, &rs) && rs.status == 200 && body.s &&
		      strstr(body.s, "2\tC:\\EMAIL.ACC\n") && strstr(body.s, "3\tC:\\DOCS\\BUDGET.XLS\n"));
		CHECK(body.s && strstr(body.s, "3\tC:\\DOCS\\BUDGET.XLS\n") < strstr(body.s, "2\tC:\\EMAIL.ACC\n"));
		sb_free(&body);
	}
	/* 13. a fourth: beyond Keep up to 3 the oldest goes, its copies and its list */
	fake_find("C:\\DOCS\\INVOICE.TXT") ? (void)0 : fake_add("C:\\DOCS\\INVOICE.TXT", 700, 1, 1, FA_ARCH);
	CHECK(backup(&b, "Older", 1, 8192, 0) == 0);
	bk_free(&b);
	CHECK(!fake_find("E:\\BACKUP\\OLDER\\V\\00000001\\C\\DOCS\\NOTES.DOC"));
	CHECK(!fake_find("E:\\BACKUP\\OLDER\\M\\00000001.MAN") && fake_find("E:\\BACKUP\\OLDER\\M\\00000004.MAN"));
	CHECK(sized("Older", v1, "C:\\DOCS\\NOTES.DOC", "C:\\DOCS\\NOTES.DOC", 0) == -1);
	CHECK(sized("Older", v2, "C:\\EMAIL.ACC", "C:\\EMAIL.ACC", &same) == 4000 && same);
	/* 14. a commit cut short (the power gone after two files moved): the next backup finishes it first */
	fake_find("C:\\DOCS\\NOTES.DOC")->size = 9000;
	fake_find("C:\\DOCS\\NOTES.DOC")->attr |= FA_ARCH;
	fake_find("C:\\DOCS\\BUDGET.XLS")->size = 90000;
	fake_find("C:\\DOCS\\BUDGET.XLS")->attr |= FA_ARCH;
	fake_find("C:\\DOCS\\SUB\\L\x82TTRE.TXT")->size = 200;
	fake_find("C:\\DOCS\\SUB\\L\x82TTRE.TXT")->attr |= FA_ARCH;
	lg_test_cut = 2;
	CHECK(backup(&b, "Older", 1, 8192, 0) == -1);
	bk_free(&b);
	CHECK(fake_find("E:\\BACKUP\\OLDER\\COMMIT.NEW") != 0);
	CHECK(backup(&b, "Older", 1, 8192, 0) == 0 && b.files_sent == 0);
	bk_free(&b);
	CHECK(!fake_find("E:\\BACKUP\\OLDER\\COMMIT.NEW"));
	{
		char url[600];
		SBUF body;
		HTTPRESP rs;
		int lines = 0;
		long i;
		char newest[24] = "";
		url_of(url, sizeof(url), "versions");
		url_add(url, sizeof(url), "a", "Falcon");
		url_add(url, sizeof(url), "s", "Older");
		sb_init(&body);
		CHECK(get(url, &body, &rs) && rs.status == 200);
		for (i = 0; i < body.len; i++)
			lines += body.s[i] == '\n';
		CHECK(lines == 3);
		for (i = 0; body.s && body.s[i] && body.s[i] != '\t' && i < 23; i++)
			newest[i] = body.s[i];
		newest[i] = 0;
		{
			/* the one before it: the version the cut commit made, finished */
			char *l2 = body.s ? strchr(body.s, '\n') : 0, cutv[24];
			for (i = 0; l2 && l2[1 + i] && l2[1 + i] != '\t' && i < 23; i++)
				cutv[i] = l2[1 + i];
			cutv[i] = 0;
			CHECK(sized("Older", cutv, "C:\\DOCS\\NOTES.DOC", "C:\\DOCS\\NOTES.DOC", &same) == 9000 && same);
			CHECK(sized("Older", cutv, "C:\\DOCS\\BUDGET.XLS", "C:\\DOCS\\BUDGET.XLS", &same) == 90000 && same);
		}
		sb_free(&body);
		/* the cut version (the one before the last) and the last both whole */
		CHECK(sized("Older", newest, "C:\\DOCS\\NOTES.DOC", "C:\\DOCS\\NOTES.DOC", &same) == 9000 && same);
		CHECK(sized("Older", newest, "C:\\DOCS\\BUDGET.XLS", "C:\\DOCS\\BUDGET.XLS", &same) == 90000 && same);
		CHECK(sized("Older", newest, "C:\\DOCS\\SUB\\L\x82TTRE.TXT", "C:\\DOCS\\SUB\\L\x82TTRE.TXT", &same) == 200 &&
		      same);
	}
	/* 15. the backup folder inside a set's own folders is never backed up */
	{
		static const char *r2[] = { "E:\\" };
		SCANSET w2 = { r2, 1, "", 1, "E:\\BACKUP" };
		BACKUP c;
		int st;
		fake_add("E:\\MINE.TXT", 10, 1, 1, FA_ARCH);
		CHECK(bk_begin(&c, gate, 0, "Falcon", "Whole", &w2, 3, 1, 8192) == 0);
		while ((st = bk_step(&c)) > 0)
			;
		CHECK(st == 0 && c.files_sent == 1 && c.scan.nf == 1);
		bk_free(&c);
	}
}

int main(int argc, char **argv)
{
	BACKUP b;
	char v1[24], cmd[600];
	if (argc == 2 && !strcmp(argv[1], "local")) {
		local = 1;
		gate = "file:E:\\BACKUP";
		port = 0;
		fake_clear();
		fake_add("E:\\BACKUP", 0, 0, 0, FA_DIR);
	} else if (argc < 3)
		return 2;
	else {
		port = (unsigned short)atoi(argv[1]);
		store = argv[2];
	}
	setvbuf(stdout, 0, _IONBF, 0);
	strcpy(http_user_agent, "EBackup/test (Atari)");

	/* 1. the first backup: every file New, sent in pieces, the bits cleared once safe */
	files();
	CHECK(backup(&b, "Documents", 1, 8192, 0) == 0);
	CHECK(b.files_sent == 5 && b.bytes_sent == 100000 + 12000 + 0 + 300 + 4000);
	CHECK(b.scan.count[SM_NEW] == 5 && b.files_left_out == 0);
	CHECK(!(fake_find("C:\\DOCS\\BUDGET.XLS")->attr & FA_ARCH) && !(fake_find("C:\\EMAIL.ACC")->attr & FA_ARCH));
	CHECK(fake_find("C:\\DOCS\\SUB\\L\x82TTRE.TXT")->attr == FA_RDONLY);	/* the bit alone cleared */
	CHECK(fake_find("C:\\DOCS\\OLD.BAK")->attr & FA_ARCH);			/* left out: untouched */
	strcpy(v1, b.version);
	CHECK(v1[0] == '2');
	CHECK(same_bytes("Documents", v1, "C:\\DOCS\\BUDGET.XLS"));
	CHECK(same_bytes("Documents", v1, "C:\\DOCS\\SUB\\L\x82TTRE.TXT"));
	CHECK(same_bytes("Documents", v1, "C:\\DOCS\\EMPTY.TXT"));
	bk_free(&b);

	/* 2. nothing changed: nothing sent, a version all the same (its files shared on the Gateway) */
	CHECK(backup(&b, "Documents", 1, 8192, 0) == 0);
	CHECK(b.files_sent == 0 && b.scan.count[SM_SAME] == 5 && strcmp(b.version, v1) > 0);
	bk_free(&b);

	/* 3. one changed (date and size, bit set), one deleted, one new */
	fake_find("C:\\DOCS\\NOTES.DOC")->size = 13000;
	fake_find("C:\\DOCS\\NOTES.DOC")->date++;
	fake_find("C:\\DOCS\\NOTES.DOC")->attr |= FA_ARCH;
	fake_find("C:\\EMAIL.ACC")->path[0] = 'X';			/* gone from C:\ */
	fake_add("C:\\DOCS\\INVOICE.TXT", 700, 0x5588, 0x9000, FA_ARCH);
	CHECK(backup(&b, "Documents", 1, 8192, 0) == 0);
	CHECK(b.files_sent == 2 && b.scan.count[SM_CHANGED] == 1 && b.scan.count[SM_NEW] == 1 &&
	      b.scan.count[SM_DELETED] == 1);
	CHECK(same_bytes("Documents", b.version, "C:\\DOCS\\NOTES.DOC"));
	CHECK(same_bytes("Documents", b.version, "C:\\DOCS\\BUDGET.XLS"));	/* kept from before */
	bk_free(&b);

	/* 3b. written and put back as it was (the bit set, its size, date and time the Gateway's): identical, Same,
	   not sent (decided 14 Dec 2026) */
	fake_find("C:\\DOCS\\BUDGET.XLS")->attr |= FA_ARCH;
	CHECK(backup(&b, "Documents", 1, 8192, 0) == 0 && b.files_sent == 0 && b.scan.count[SM_CHANGED] == 0);
	bk_free(&b);
	fake_find("C:\\DOCS\\BUDGET.XLS")->attr &= ~FA_ARCH;

	/* 4. the date alone, without the bit: with "Also compare date and size" it is Changed and sent; without, the
	   walk takes it as Same, but the Gateway keeps a version as the Atari has it: its commit finds the date not the
	   last version's, asks for the file, and it is sent all the same (one round more) */
	fake_find("C:\\DOCS\\INVOICE.TXT")->time += 2;
	CHECK(backup(&b, "Documents", 1, 8192, 0) == 0 && b.files_sent == 1 && b.scan.count[SM_CHANGED] == 1 &&
	      b.rounds == 0);
	bk_free(&b);
	fake_find("C:\\DOCS\\INVOICE.TXT")->time += 2;
	walk.datesize = 0;
	CHECK(backup(&b, "Documents", 1, 8192, 0) == 0 && b.files_sent == 1 && b.scan.count[SM_SAME] == 5 &&
	      b.rounds == 1);
	bk_free(&b);
	walk.datesize = 1;

	/* 5. a file that changes once while it is read: read again from its start and sent (written: its bit and date) */
	fake_find("C:\\DOCS\\BUDGET.XLS")->attr |= FA_ARCH;
	fake_find("C:\\DOCS\\BUDGET.XLS")->date++;
	fake_change_path = "C:\\DOCS\\BUDGET.XLS";
	fake_change_at = 3;
	fake_change_every = 0;
	fake_reads = 0;
	CHECK(backup(&b, "Documents", 1, 8192, 0) == 0);
	CHECK(b.files_sent == 1 && b.files_left_out == 0);
	CHECK(!(fake_find("C:\\DOCS\\BUDGET.XLS")->attr & FA_ARCH));
	CHECK(same_bytes("Documents", b.version, "C:\\DOCS\\BUDGET.XLS"));
	bk_free(&b);
	/* changing all the time: left out, its bit kept, the backup made without it */
	fake_find("C:\\DOCS\\BUDGET.XLS")->attr |= FA_ARCH;
	fake_find("C:\\DOCS\\BUDGET.XLS")->date++;
	fake_change_at = 2;
	fake_change_every = 1;
	fake_reads = 0;
	CHECK(backup(&b, "Documents", 1, 8192, 0) == 0);
	CHECK(b.files_sent == 0 && b.files_left_out == 1);
	CHECK(fake_find("C:\\DOCS\\BUDGET.XLS")->attr & FA_ARCH);
	bk_free(&b);
	fake_change_path = 0;

	/* 6. a backup cut short goes on: the files safe already are not sent again */
	files();
	/* stopped once a file is safe and the next one is part sent (its pieces, or to backupgate 1.3 its whole
	   request begun) */
	CHECK(bk_begin(&b, gate, port, "Falcon", "Resume", &walk, 3, 1, 4096) == 0);
	b.read_step = read_step;
	{
		int r, mid = 0;
		while ((r = bk_step(&b)) > 0 && !(mid = b.files_sent >= 1 && b.state == XS_SEND && b.off > 0))
			;
		CHECK(mid);
	}
	{
		long sent = b.files_sent;
		bk_free(&b);
		CHECK(sent >= 1);
		/* Compare meanwhile: what the backup cut short has safe is Same, the rest New (an identical file is
		   never marked anything else, decided 14 Dec 2026; backupgate 1.6's partial, or the drive's) */
		CHECK(bk_begin(&b, gate, port, "Falcon", "Resume", &walk, 3, 1, 4096) == 0);
		b.compare = 1;
		while (bk_step(&b) > 0)
			;
		CHECK(b.state == XS_DONE && b.files_sent == 0);
		if (!port || !getenv("ITEST_OLD_GATE"))
			CHECK(b.scan.count[SM_SAME] >= sent && b.scan.count[SM_SAME] + b.scan.count[SM_NEW] == 5);
		else				/* (a Gateway before 1.6: the last version's marks, as before) */
			CHECK(b.scan.count[SM_NEW] == 5);
		bk_free(&b);
		CHECK(backup(&b, "Resume", 1, 4096, 0) == 0);
		CHECK(b.bytes_safe > 0);		/* (the progress counts them done) */
		/* (one more may be safe than counted: to the Gateway a piece goes before the last one's answer is read,
		   and a file whose last piece went before the stop is safe there, its answer never read) */
		CHECK(b.files_sent == 5 - sent || (b.pipe && b.files_sent == 4 - sent));
		CHECK(same_bytes("Resume", b.version, "C:\\DOCS\\BUDGET.XLS"));
		CHECK(b.stream == (port != 0 && !getenv("ITEST_OLD_GATE")));	/* each file whole to backupgate 1.3 */
		bk_free(&b);
	}

	/* 6b. a slow disk, a read costing more than a slice (24 ms, and 0.5 ms a KB more; a Falcon's slice 20 ms):
	   to the Gateway the whole file's reads grow to fit a turn, not collapse to the floor. 0.9 sized the part by
	   the whole step and read BUDGET.XLS's 100,000 bytes 1 KB at a time, some 98 reads */
	if (port && !getenv("ITEST_OLD_GATE")) {	/* (whole files: backupgate 1.3 or later) */
		unsigned short slice = eb_slice_ms;
		files();
		fake_read_ms = 24;
		fake_read_us_kb = 500;
		eb_slice_ms = 20;
		fs_keep_open = 1;		/* (as the program, where a read's size follows its time) */
		CHECK(backup(&b, "SlowDisk", 1, 32768, 0) == 0 && b.files_sent == 5);
		printf("  a slow disk: %ld reads, the last %ld bytes, %lu ms reading\n", b.opens,
		       b.io_step > 0 ? b.io_step : 0L, b.rd_ms);
		CHECK(b.io_step >= 16384);
		CHECK(b.opens <= 16);		/* five files, BUDGET.XLS in parts of 4, 8, 16 and 32 KB */
		CHECK(same_bytes("SlowDisk", b.version, "C:\\DOCS\\BUDGET.XLS"));
		bk_free(&b);
		fake_read_ms = fake_read_us_kb = 0;
		eb_slice_ms = slice;
		fs_keep_open = 0;
	}

	/* 7. "Clear the archive bit" off: the bits stay; a piece's CRC 5000 bytes a step (the UI's read_step) */
	files();
	read_step = 5000;
	CHECK(backup(&b, "KeepBits", 0, 32768, 0) == 0 && b.files_sent == 5);
	/* the files not kept open (fs_keep_open 0, as the accessory on a single-tasking TOS): a piece in one read,
	   not 5000 bytes a read, so a seek a piece (BUDGET.XLS 4, NOTES.DOC, L\x82TTRE.TXT and EMAIL.ACC 1 each) */
	CHECK(b.opens == 7);
	CHECK(fake_find("C:\\DOCS\\BUDGET.XLS")->attr & FA_ARCH);
	CHECK(same_bytes("KeepBits", b.version, "C:\\DOCS\\BUDGET.XLS"));
	read_step = 0;
	bk_free(&b);

	/* 8. a file the Gateway has in no version (the versions removed by hand): sent when commit says so (the
	   Gateway's: a drive's store trusts its LATEST, so as not to look at every file each backup) */
	if (!local) {
	files();
	CHECK(backup(&b, "Missing", 1, 8192, 0) == 0);
	bk_free(&b);
	snprintf(cmd, sizeof(cmd), "rm '%s/Falcon/Missing/'2*/C/DOCS/NOTES.DOC", store);
	CHECK(system(cmd) == 0);
	CHECK(backup(&b, "Missing", 1, 8192, 0) == 0);
	CHECK(b.scan.count[SM_SAME] == 5 && b.files_sent == 1 && b.rounds == 1);
	CHECK(same_bytes("Missing", b.version, "C:\\DOCS\\BUDGET.XLS"));
	bk_free(&b);
	}

	/* 9. versions beyond "Keep up to N" (3 here) gone on the Gateway */
	{
		char url[200];
		SBUF body;
		HTTPRESP rs;
		char err[100];
		int lines = 0;
		long i;
		url_of(url, sizeof(url), "versions");
		url_add(url, sizeof(url), "a", "Falcon");
		url_add(url, sizeof(url), "s", "Documents");
		sb_init(&body);
		(void)err;
		CHECK(get(url, &body, &rs) && rs.status == 200);
		for (i = 0; i < body.len; i++)
			lines += body.s[i] == '\n';
		CHECK(lines == 3);
		sb_free(&body);
	}

	/* 10. Restore: the first version of Documents to a folder, byte for byte, dated and with its attributes */
	{
		RESTORE r;
		files();
		CHECK(backup(&b, "Back", 1, 8192, 0) == 0);
		strcpy(v1, b.version);
		bk_free(&b);
		CHECK(restore(&r, "Back", v1, 0, "D:\\R", 0, 4096) == 0);
		CHECK(r.files_done == 5 && r.files_skipped == 0 && r.bytes_done == 116300);
		rs_free(&r);
		CHECK(same_file("D:\\R\\DOCS\\BUDGET.XLS", "C:\\DOCS\\BUDGET.XLS", 100000));
		CHECK(same_file("D:\\R\\DOCS\\SUB\\L\x82TTRE.TXT", "C:\\DOCS\\SUB\\L\x82TTRE.TXT", 300));
		CHECK(fake_find("D:\\R\\DOCS\\EMPTY.TXT") && fake_find("D:\\R\\DOCS\\EMPTY.TXT")->size == 0);
		CHECK(fake_find("D:\\R\\DOCS\\SUB\\L\x82TTRE.TXT")->attr == FA_RDONLY);	/* no archive bit */
		CHECK(fake_find("D:\\R\\DOCS\\BUDGET.XLS")->date == 0x5588 &&
		      fake_find("D:\\R\\DOCS\\BUDGET.XLS")->time == 0x9000);
		CHECK(fake_find("D:\\R\\DOCS\\SUB") && (fake_find("D:\\R\\DOCS\\SUB")->attr & FA_DIR));
		CHECK(!fake_find("D:\\R\\DOCS\\ebackup.$$$"));
		/* to their place, asking: Skip keeps every file as it is */
		fake_find("C:\\DOCS\\NOTES.DOC")->size = 5;
		CHECK(restore(&r, "Back", v1, "C:\\DOCS\\", 0, RA_SKIP, 8192) == 4);
		CHECK(r.files_done == 0 && r.files_skipped == 4 && fake_find("C:\\DOCS\\NOTES.DOC")->size == 5);
		rs_free(&r);
		/* Replace: the file as it was */
		CHECK(restore(&r, "Back", v1, "C:\\DOCS\\NOTES", 0, RA_REPLACE, 8192) == 1);
		CHECK(r.files_done == 1 && fake_find("C:\\DOCS\\NOTES.DOC")->size == 12000);
		rs_free(&r);
		/* Cancel: stopped at the first */
		CHECK(restore(&r, "Back", v1, "C:\\DOCS\\", 0, RA_CANCEL, 8192) == -1);
		CHECK(r.error == XE_STOPPED && r.files_done == 0);
		rs_free(&r);
		/* a file the version hasn't: the Gateway's refusal, said */
		CHECK(rs_begin(&r, gate, port, "Falcon", "Back", v1, 0, 8192) == 0);
		CHECK(rs_add(&r, "C:\\NO.TXT", "D:\\NO.TXT", 10, 0, 0, 0, 0) == 0);
		CHECK(rs_step(&r) == -1 && r.error == XE_REFUSED && r.status == 404);
		rs_free(&r);
	}

	if (local)
		local_only();

	/* 11. no Gateway there (no folder): said, not hung */
	http_close_all();
	port = 1;
	if (local) {
		gate = "file:Q:\\NONE";
		port = 0;
	}
	CHECK(backup(&b, "Documents", 1, 8192, 0) == -1 && b.error == XE_GATE);
	bk_free(&b);

	printf("%d checks, %d failed\n", checks, fails);
	return fails != 0;
}
