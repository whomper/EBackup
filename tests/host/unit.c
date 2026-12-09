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
#include "store.h"
#include "sched.h"
#include "util.h"
#include "plat.h"
#include <sys/stat.h>
#include <unistd.h>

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
	SCANSET set = { roots, 2, "*.BAK *.TMP CACHE", 1, 0 };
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
		SCANSET s2 = { r2, 1, 0, 1, 0 };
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
		SCANSET s3 = { r3, 1, 0, 1, 0 };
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

static char *slurp(const char *path)
{
	long n;
	return pf_load(path, &n);
}

static void test_store(void)
{
	char path[] = "/tmp/ebackup-unit-XXXXXX";
	char inf[64], w[24], *t;
	BSET *s;
	struct stat st1, st2;
	int fd = mkstemp(path);
	close(fd);
	unlink(path);
	snprintf(inf, sizeof(inf), "%s", path);

	/* no file: the defaults, the name from the machine */
	store_init(inf, "Falcon");
	CHECK(!strcmp(opt.atari, "Falcon") && opt.keep == 5 && opt.clearbit && opt.datesize && !opt.atstart &&
	      opt.askover && opt.gateport == 8980 && nsets == 0);
	CHECK(store_save() == 1);			/* the first save writes it */
	CHECK(store_save() == 0);			/* nothing changed: nothing written */

	/* sets made, saved, read back */
	s = set_new();
	strcpy(s->name, "Documents");
	strcpy(s->folder[s->nfolder++], "C:\\DOCS");
	strcpy(s->folder[s->nfolder++], "C:\\LETTERS");
	strcpy(s->leaveout, "*.BAK *.TMP");
	when_parse(s, "daily 18:00");
	s = set_new();
	strcpy(s->name, "Boot disk");
	strcpy(s->folder[s->nfolder++], "C:\\AUTO");
	strcpy(s->folder[s->nfolder++], "C:\\*.ACC");
	when_parse(s, "every 4");
	opt.keep = 7;
	strcpy(opt.gate, "192.168.1.x");
	CHECK(store_save() == 1);
	t = slurp(inf);
	CHECK(t && strstr(t, "[OPTIONS]\r\n\r\n") && strstr(t, "KEEP=7\r\n\r\n") &&
	      strstr(t, "[SET]\r\n\r\n; the set's name\r\nNAME=Documents\r\n\r\n") &&
	      strstr(t, "FOLDER=C:\\DOCS\r\n\r\nFOLDER=C:\\LETTERS\r\n\r\n") && strstr(t, "WHEN=daily 18:00") &&
	      strstr(t, "WHEN=every 4") && !strstr(t, "NATFEATS"));
	free(t);
	store_init(inf, "ST");
	CHECK(!strcmp(opt.atari, "Falcon") && opt.keep == 7 && !strcmp(opt.gate, "192.168.1.x") && nsets == 2);
	CHECK(nsets == 2 && !strcmp(sets[0]->name, "Documents") && sets[0]->nfolder == 2 &&
	      !strcmp(sets[0]->folder[1], "C:\\LETTERS") && !strcmp(sets[0]->leaveout, "*.BAK *.TMP") &&
	      sets[0]->when == W_DAILY && sets[0]->at_h == 18 && sets[0]->at_m == 0);
	CHECK(nsets == 2 && sets[1]->when == W_EVERY && sets[1]->every == 4 && !strcmp(sets[1]->folder[1], "C:\\*.ACC"));
	/* read back and nothing changed: the file isn't touched (its date stays) */
	stat(inf, &st1);
	CHECK(store_save() == 0);
	stat(inf, &st2);
	CHECK(st1.st_mtime == st2.st_mtime && st1.st_ino == st2.st_ino);
	/* a set removed is a change */
	set_delete(sets[0]);
	CHECK(nsets == 1 && store_save() == 1);

	/* WHEN in every form, and what isn't one: by hand */
	s = sets[0];
	when_parse(s, "daily 9:05");
	when_text(s, w, sizeof(w));
	CHECK(s->when == W_DAILY && !strcmp(w, "daily 09:05"));
	when_parse(s, "START");
	CHECK(s->when == W_START);
	when_parse(s, "daily 24:00");
	CHECK(s->when == W_HAND);
	when_parse(s, "every 0");
	CHECK(s->when == W_HAND);
	when_parse(s, "every 100");
	CHECK(s->when == W_HAND);
	when_parse(s, "daily 18:00x");
	CHECK(s->when == W_HAND);

	/* keys in any case, notes and unknown keys ignored, numbers out of range: the default */
	{
		FILE *f = fopen(inf, "wb");
		fputs("; a note\r\n[OPTIONS]\r\nkeep=500\r\nAtari=Mega STE\r\nGATEPORT=43451\r\nWHATEVER=1\r\nNATFEATS=1\r\n"
		      "[SET]\r\nname=A\r\nfolder=C:\\X\r\nwhen=nonsense\r\n", f);
		fclose(f);
	}
	store_init(inf, "ST");
	CHECK(opt.gateport == 43451);		/* past a short's range: kept (a port up to 65535) */
	CHECK(opt.keep == 5 && !strcmp(opt.atari, "Mega STE") && opt.natfeats == 1 && nsets == 1 &&
	      sets[0]->when == W_HAND && !strcmp(sets[0]->folder[0], "C:\\X"));
	CHECK(store_save() == 0);			/* read, nothing changed: the file as it was */
	opt.keep = 6;
	CHECK(store_save() == 1);			/* a change: written whole, NATFEATS kept, the unknown key gone */
	t = slurp(inf);
	CHECK(t && strstr(t, "NATFEATS=1") && !strstr(t, "WHATEVER") && strstr(t, "KEEP=6"));
	free(t);
	unlink(inf);
	while (nsets)
		set_delete(sets[0]);
}

/* the schedule (sched.c): the calendar, and when a set is due */
static void test_sched(void)
{
	PFTIME t = { 2026, 12, 9, 18, 30, 0 }, u;
	BSET s;
	long now = sched_minutes(&t), m;
	char txt[20];
	/* the calendar both ways, leap years and the year's turn too */
	sched_time(now, &u);
	CHECK(u.year == 2026 && u.mon == 12 && u.day == 9 && u.hour == 18 && u.min == 30);
	t.year = 2028; t.mon = 2; t.day = 29; t.hour = 0; t.min = 0;
	m = sched_minutes(&t);
	sched_time(m + 1440, &u);
	CHECK(u.year == 2028 && u.mon == 3 && u.day == 1);
	t.year = 2026; t.mon = 12; t.day = 31; t.hour = 23; t.min = 59;
	sched_time(sched_minutes(&t) + 1, &u);
	CHECK(u.year == 2027 && u.mon == 1 && u.day == 1 && u.hour == 0 && u.min == 0);
	t.year = 1999;
	CHECK(sched_minutes(&t) == 0);
	sched_text(now, txt, sizeof(txt));
	CHECK(!strcmp(txt, "2026-12-09 18:30") && sched_parse(txt) == now);
	CHECK(sched_parse("2026-12-09 24:00") == 0 && sched_parse("") == 0 && sched_parse("2026-12-09") == 0);

	memset(&s, 0, sizeof(s));
	s.nfolder = 1;
	/* by hand: never */
	s.when = W_HAND;
	CHECK(!sched_due(&s, now, 0) && sched_next(&s, now, 0) == 0);
	/* daily at 18:00: due at 18:30 when last backed up yesterday; not after today's */
	s.when = W_DAILY;
	s.at_h = 18;
	s.at_m = 0;
	s.last = now - 1440;
	CHECK(sched_due(&s, now, 1));
	s.last = now - 20;		/* 18:10 today */
	CHECK(!sched_due(&s, now, 1) && sched_next(&s, now, 1) == now - 30 + 1440);
	/* at 17:00, backed up yesterday at 18:05: not due until 18:00 */
	s.last = now - 1440 - 25;
	CHECK(!sched_due(&s, now - 90, 1) && sched_next(&s, now - 90, 1) == now - 30);
	/* the machine off over a day: due at once */
	s.last = now - 3 * 1440;
	CHECK(sched_due(&s, now - 90, 1));
	/* every 4 hours */
	s.when = W_EVERY;
	s.every = 4;
	s.last = 0;
	CHECK(sched_due(&s, now, 1));
	s.last = now - 239;
	CHECK(!sched_due(&s, now, 1) && sched_next(&s, now, 1) == now + 1);
	s.last = now - 240;
	CHECK(sched_due(&s, now, 1));
	/* at start: once a boot */
	s.when = W_START;
	CHECK(sched_due(&s, now, 0) && !sched_due(&s, now, 1) && sched_next(&s, now, 1) == 0);
	/* a set with no folder is never due */
	s.nfolder = 0;
	s.when = W_EVERY;
	s.last = 0;
	CHECK(!sched_due(&s, now, 1));
	/* LAST= in EBACKUP.INF, written and read again */
	{
		char inf[] = "/tmp/ebackup-sched-XXXXXX";
		int fd = mkstemp(inf);
		char *text;
		BSET *b;
		close(fd);
		unlink(inf);
		store_init(inf, "ST");
		b = set_new();
		str_copy(b->name, "Docs", sizeof(b->name));
		b->nfolder = 1;
		str_copy(b->folder[0], "C:\\DOCS", FOLDERLEN);
		b->last = now;
		CHECK(store_save() == 1);
		text = pf_load(inf, 0);
		CHECK(text && strstr(text, "LAST=2026-12-09 18:30"));
		free(text);
		store_init(inf, "ST");
		CHECK(nsets == 1 && sets[0]->last == now);
		unlink(inf);
		while (nsets)
			set_delete(sets[0]);
	}
}

int main(void)
{
	test_manifest();
	test_scan();
	test_store();
	test_sched();
	printf("%d checks, %d failed\n", checks, fails);
	return fails != 0;
}
