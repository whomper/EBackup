/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * itest.c - the backup engine (src/xfer.c) against a real backupgate
 * (tests/itest.py starts it on a store of its own and gives its port and
 * store), over the tests' file system (fakefs.c), so the archive bits and a
 * file changing while it is read are the test's to set:
 *
 *   itest PORT STORE
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "xfer.h"
#include "http.h"
#include "conn.h"
#include "fakefs.h"
#include "util.h"

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static unsigned short port;
static const char *store;
static const char *roots[] = { "C:\\DOCS", "C:\\*.ACC" };
static SCANSET walk = { roots, 2, "*.BAK", 1 };

/* a backup run to its end (or stop_after steps): its result, b kept for the checks */
static int backup(BACKUP *b, const char *set, short clearbit, long piece, int stop_after)
{
	int r, steps = 0;
	CHECK(bk_begin(b, "127.0.0.1", port, "Falcon", set, &walk, 3, clearbit, piece) == 0);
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
	snprintf(url, sizeof(url), "http://127.0.0.1:%u/v1/file", port);
	url_add(url, sizeof(url), "a", "Falcon");
	url_add(url, sizeof(url), "s", set);
	url_add(url, sizeof(url), "v", version);
	url_add(url, sizeof(url), "p", path);
	sb_init(&body);
	ok = http_get(url, HTTP_ANY, 0, 0, &body, 1L << 20, &rs, err, sizeof(err)) && rs.status == 200 &&
	     f && body.len == f->size;
	for (i = 0; ok && i < body.len; i++)
		ok = (unsigned char)body.s[i] == fake_byte(f, i);
	sb_free(&body);
	return ok;
}

static void files(void)
{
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

int main(int argc, char **argv)
{
	BACKUP b;
	char v1[24], cmd[600];
	if (argc < 3)
		return 2;
	port = (unsigned short)atoi(argv[1]);
	store = argv[2];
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

	/* 5. a file that changes once while it is read: read again from its start and sent */
	fake_find("C:\\DOCS\\BUDGET.XLS")->attr |= FA_ARCH;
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
	CHECK(backup(&b, "Resume", 1, 4096, 33) == 2);	/* BUDGET.XLS's 25 pieces and more: stopped */
	{
		long sent = b.files_sent;
		bk_free(&b);
		CHECK(sent >= 1);
		CHECK(backup(&b, "Resume", 1, 4096, 0) == 0);
		CHECK(b.files_sent == 5 - sent);
		CHECK(same_bytes("Resume", b.version, "C:\\DOCS\\BUDGET.XLS"));
		bk_free(&b);
	}

	/* 7. "Clear the archive bit" off: the bits stay */
	files();
	CHECK(backup(&b, "KeepBits", 0, 32768, 0) == 0 && b.files_sent == 5);
	CHECK(fake_find("C:\\DOCS\\BUDGET.XLS")->attr & FA_ARCH);
	bk_free(&b);

	/* 8. a file the Gateway has in no version (the versions removed by hand): sent when commit says so */
	files();
	CHECK(backup(&b, "Missing", 1, 8192, 0) == 0);
	bk_free(&b);
	snprintf(cmd, sizeof(cmd), "rm '%s/Falcon/Missing/'2*/C/DOCS/NOTES.DOC", store);
	CHECK(system(cmd) == 0);
	CHECK(backup(&b, "Missing", 1, 8192, 0) == 0);
	CHECK(b.scan.count[SM_SAME] == 5 && b.files_sent == 1 && b.rounds == 1);
	CHECK(same_bytes("Missing", b.version, "C:\\DOCS\\BUDGET.XLS"));
	bk_free(&b);

	/* 9. versions beyond "Keep up to N" (3 here) gone on the Gateway */
	{
		char url[200];
		SBUF body;
		HTTPRESP rs;
		char err[100];
		int lines = 0;
		long i;
		snprintf(url, sizeof(url), "http://127.0.0.1:%u/v1/versions", port);
		url_add(url, sizeof(url), "a", "Falcon");
		url_add(url, sizeof(url), "s", "Documents");
		sb_init(&body);
		CHECK(http_get(url, HTTP_ANY, 0, 0, &body, 1L << 16, &rs, err, sizeof(err)) && rs.status == 200);
		for (i = 0; i < body.len; i++)
			lines += body.s[i] == '\n';
		CHECK(lines == 3);
		sb_free(&body);
	}

	/* 10. no Gateway there: said, not hung */
	http_close_all();
	port = 1;
	CHECK(backup(&b, "Documents", 1, 8192, 0) == -1 && b.error == XE_GATE);
	bk_free(&b);

	printf("%d checks, %d failed\n", checks, fails);
	return fails != 0;
}
