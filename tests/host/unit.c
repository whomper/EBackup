/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * unit.c - the backup engine's tests on this computer (make test): the
 * manifest as backupgate writes it, and the walk's marks on a file system
 * of the tests' own (fakefs.c), under AddressSanitizer.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "manifest.h"
#include "scan.h"
#include "fakefs.h"

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static char *dup_text(const char *s)
{
	char *d = malloc(strlen(s) + 1);
	strcpy(d, s);
	return d;
}

static void test_manifest(void)
{
	MANIFEST m;
	const char *t = "EBACKUP 1 2026-12-08_180000 3\n"
			"38912\t21896\t36864\t0\t1a2b3c4d\tC:\\DOCS\\BUDGET.XLS\n"
			"12\t21890\t4096\t1\tffffffff\tC:\\DOCS\\NOTES.DOC\n"
			"0\t0\t0\t0\t00000000\tD:\\L\x82TTRE.TXT\n";
	MENT *e;
	CHECK(man_parse(&m, dup_text(t), (long)strlen(t)));
	CHECK(m.n == 3);
	CHECK(!strcmp(m.version, "2026-12-08_180000"));
	e = man_find(&m, "C:\\DOCS\\BUDGET.XLS");
	CHECK(e && e->size == 38912 && e->date == 21896 && e->time == 36864 && e->crc == 0x1a2b3c4dUL);
	e = man_find(&m, "C:\\DOCS\\NOTES.DOC");
	CHECK(e && e->attr == 1 && e->crc == 0xffffffffUL);
	CHECK(man_find(&m, "D:\\L\x82TTRE.TXT") != 0);
	CHECK(man_find(&m, "C:\\DOCS\\NONE") == 0);
	man_free(&m);

	t = "EBACKUP 1 - 0\n";
	CHECK(man_parse(&m, dup_text(t), (long)strlen(t)));
	CHECK(m.n == 0 && m.version[0] == 0);
	CHECK(man_find(&m, "C:\\X") == 0);
	man_free(&m);

	/* what isn't a manifest, or a line cut short, is refused whole */
	t = "<html>";
	CHECK(!man_parse(&m, dup_text(t), (long)strlen(t)));
	t = "EBACKUP 1 v 1\n12\t1\t1\t0\tzz\tC:\\X\n";
	CHECK(!man_parse(&m, dup_text(t), (long)strlen(t)));
	t = "EBACKUP 1 v 1\n12\t1\t1\n";
	CHECK(!man_parse(&m, dup_text(t), (long)strlen(t)));
	CHECK(!man_parse(&m, 0, 0));

	/* many entries: every one found (the hash's slots wrap) */
	{
		char *big = malloc(2000 * 64 + 64), *p = big;
		int i, found = 0;
		p += sprintf(p, "EBACKUP 1 v 2000\n");
		for (i = 0; i < 2000; i++)
			p += sprintf(p, "%d\t1\t2\t0\t%08x\tC:\\F\\FILE%04d.TXT\n", i, i, i);
		CHECK(man_parse(&m, big, p - big));
		for (i = 0; i < 2000; i++) {
			char name[40];
			sprintf(name, "C:\\F\\FILE%04d.TXT", i);
			e = man_find(&m, name);
			found += e && e->size == i && e->crc == (unsigned long)i;
		}
		CHECK(found == 2000);
		man_free(&m);
	}
}

static void run(SCAN *s, const SCANSET *set, MANIFEST *m)
{
	int r, steps = 0;
	scan_begin(s, set, m);
	while ((r = scan_step(s)) > 0)
		steps++;
	CHECK(r == 0 && s->done);
	CHECK(steps < 1000);
}

static int mark_of(const SCAN *s, const char *path)
{
	long i;
	for (i = 0; i < s->nf; i++)
		if (!strcmp(s->f[i].path, path))
			return s->f[i].mark;
	return -1;
}

static void test_scan(void)
{
	static const char *roots[] = { "C:\\DOCS", "C:\\*.ACC" };
	SCANSET set = { roots, 2, "*.BAK *.TMP CACHE", 1 };
	MANIFEST m;
	SCAN s;
	const char *t = "EBACKUP 1 v 6\n"
			"38\t100\t200\t0\t00000001\tC:\\DOCS\\BUDGET.XLS\n"
			"12\t100\t200\t0\t00000002\tC:\\DOCS\\NOTES.DOC\n"
			"12\t100\t200\t0\t00000003\tC:\\DOCS\\SAME.DOC\n"
			"9\t100\t200\t0\t00000004\tC:\\DOCS\\OLDPLAN.DOC\n"
			"5\t100\t200\t0\t00000005\tC:\\DOCS\\SUB\\DEEP.TXT\n"
			"7\t100\t200\t0\t00000006\tC:\\EMAIL.ACC\n";
	fake_clear();
	fake_add("C:\\DOCS", 0, 0, 0, FA_DIR);
	fake_add("C:\\DOCS\\BUDGET.XLS", 40, 101, 200, 0);	/* size and date: Changed */
	fake_add("C:\\DOCS\\NOTES.DOC", 12, 100, 200, FA_ARCH);	/* the bit alone: Changed */
	fake_add("C:\\DOCS\\SAME.DOC", 12, 100, 200, 0);
	fake_add("C:\\DOCS\\INVOICE.TXT", 4, 100, 200, FA_ARCH);	/* New */
	fake_add("C:\\DOCS\\X.BAK", 4, 100, 200, FA_ARCH);	/* left out */
	fake_add("C:\\DOCS\\CACHE", 0, 0, 0, FA_DIR);		/* a folder left out */
	fake_add("C:\\DOCS\\CACHE\\A.DAT", 4, 100, 200, FA_ARCH);
	fake_add("C:\\DOCS\\SUB", 0, 0, 0, FA_DIR);
	fake_add("C:\\DOCS\\SUB\\DEEP.TXT", 5, 100, 200, 0);
	fake_add("C:\\EMAIL.ACC", 7, 100, 200, 0);
	fake_add("C:\\ECAL.ACC", 8, 100, 200, 0);		/* New, by the mask */
	fake_add("C:\\NOTME.PRG", 8, 100, 200, FA_ARCH);	/* not the mask's */
	fake_add("C:\\AUTO", 0, 0, 0, FA_DIR);			/* a mask root doesn't go down */
	fake_add("C:\\AUTO\\X.ACC", 8, 100, 200, FA_ARCH);
	CHECK(man_parse(&m, dup_text(t), (long)strlen(t)));

	run(&s, &set, &m);
	CHECK(s.nf == 7);
	CHECK(mark_of(&s, "C:\\DOCS\\BUDGET.XLS") == SM_CHANGED);
	CHECK(mark_of(&s, "C:\\DOCS\\NOTES.DOC") == SM_CHANGED);
	CHECK(mark_of(&s, "C:\\DOCS\\SAME.DOC") == SM_SAME);
	CHECK(mark_of(&s, "C:\\DOCS\\INVOICE.TXT") == SM_NEW);
	CHECK(mark_of(&s, "C:\\DOCS\\SUB\\DEEP.TXT") == SM_SAME);
	CHECK(mark_of(&s, "C:\\EMAIL.ACC") == SM_SAME);
	CHECK(mark_of(&s, "C:\\ECAL.ACC") == SM_NEW);
	CHECK(mark_of(&s, "C:\\DOCS\\X.BAK") == -1);
	CHECK(mark_of(&s, "C:\\DOCS\\CACHE\\A.DAT") == -1);
	CHECK(mark_of(&s, "C:\\NOTME.PRG") == -1);
	CHECK(mark_of(&s, "C:\\AUTO\\X.ACC") == -1);
	CHECK(s.count[SM_NEW] == 2 && s.count[SM_CHANGED] == 2 && s.count[SM_SAME] == 3);
	CHECK(s.count[SM_DELETED] == 1);			/* OLDPLAN.DOC */
	CHECK(!man_find(&m, "C:\\DOCS\\OLDPLAN.DOC")->seen);
	CHECK(s.send_bytes == 40 + 12 + 4 + 8);
	/* one listing a folder, never more: C:\DOCS, its SUB, and C:\ for the mask */
	CHECK(fake_lists == 3 && s.folders == 3);
	scan_free(&s);

	/* without "Also compare date and size" the bit alone decides */
	set.datesize = 0;
	run(&s, &set, &m);
	CHECK(mark_of(&s, "C:\\DOCS\\BUDGET.XLS") == SM_SAME);
	CHECK(mark_of(&s, "C:\\DOCS\\NOTES.DOC") == SM_CHANGED);
	scan_free(&s);
	set.datesize = 1;

	/* a set never backed up: everything New */
	man_free(&m);
	t = "EBACKUP 1 - 0\n";
	CHECK(man_parse(&m, dup_text(t), (long)strlen(t)));
	run(&s, &set, &m);
	CHECK(s.count[SM_NEW] == 7 && s.count[SM_SAME] == 0 && s.count[SM_DELETED] == 0);
	scan_free(&s);

	/* a folder that can't be read is counted, the walk goes on */
	fake_unreadable = "C:\\DOCS\\SUB";
	run(&s, &set, &m);
	CHECK(s.unread == 1 && !strcmp(s.last_unread, "C:\\DOCS\\SUB"));
	CHECK(s.nf == 6);
	scan_free(&s);
	man_free(&m);

	/* a root that is a drive's own folder, "C:\*.*" */
	{
		static const char *r2[] = { "C:\\*.*" };
		SCANSET s2 = { r2, 1, 0, 1 };
		fake_clear();
		fake_add("C:\\A.TXT", 1, 1, 1, 0);
		fake_add("C:\\D", 0, 0, 0, FA_DIR);
		fake_add("C:\\D\\B.TXT", 1, 1, 1, 0);
		run(&s, &s2, 0);
		CHECK(s.nf == 1 && mark_of(&s, "C:\\A.TXT") == SM_NEW);
		scan_free(&s);
	}

	/* many files: the paths' blocks hold them all */
	{
		static const char *r3[] = { "C:\\MANY" };
		SCANSET s3 = { r3, 1, 0, 1 };
		int i;
		fake_clear();
		fake_add("C:\\MANY", 0, 0, 0, FA_DIR);
		for (i = 0; i < 3000; i++) {
			char p[64];
			sprintf(p, "C:\\MANY\\A_LONGISH_NAME_%04d.TXT", i);
			fake_add(p, i, 1, 1, 0);
		}
		run(&s, &s3, 0);
		CHECK(s.nf == 3000 && s.count[SM_NEW] == 3000);
		CHECK(!strcmp(s.f[2999].path, "C:\\MANY\\A_LONGISH_NAME_2999.TXT"));
		scan_free(&s);
	}
}

int main(void)
{
	test_manifest();
	test_scan();
	printf("%d checks, %d failed\n", checks, fails);
	return fails != 0;
}
