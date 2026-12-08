/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * archbit.c - what TOS's own GEMDOS does with a file's archive bit
 * (FA_ARCHIVE, 0x20), for tests/hatari/archbit.py: on A:\, a real FAT
 * floppy, a file made, cleared, read, written in place, made again,
 * renamed and dated, its attributes said on the console (NatFeats) after
 * each step as "ARCH <step> attr <hex> archive SET|clear". EBackup copies
 * a file whose bit is set or whose date or size changed, so this tells
 * which of the two catches what on each TOS.
 */
#include <stdio.h>
#include <string.h>
#include "tos.h"

long nf_on = 1;
static char b[200];

static void say(const char *what, const char *name)
{
	long a = Fattrib(name, 0, 0);
	snprintf(b, sizeof(b), "ARCH %-28s attr %02lx archive %s\n", what, a & 0xff,
		 a < 0 ? "ERR" : (a & 0x20) ? "SET" : "clear");
	nf_debug(b);
}
static void clr(const char *name) { Fattrib(name, 1, 0); }

int main(void)
{
	long h;
	const char *f = "A:\\T1.TXT", *g = "A:\\T2.TXT";
	h = Fcreate(f, 0); Fwrite((short)h, 5, "hello"); Fclose((short)h);
	say("1 created", f);
	clr(f); say("2 Fattrib cleared", f);
	h = Fopen(f, 0); Fread((short)h, 5, b); Fclose((short)h);
	say("3 opened to read", f);
	h = Fopen(f, 2); Fseek(0, (short)h, 2); Fwrite((short)h, 3, "abc"); Fclose((short)h);
	say("4 opened rw, appended", f);
	clr(f);
	h = Fopen(f, 1); Fwrite((short)h, 2, "zz"); Fclose((short)h);
	say("5 opened wo, overwritten", f);
	clr(f);
	h = Fopen(f, 2); Fclose((short)h);
	say("6 opened rw, no write", f);
	clr(f);
	h = Fcreate(f, 0); Fwrite((short)h, 1, "x"); Fclose((short)h);
	say("7 Fcreate over existing", f);
	clr(f);
	Frename(f, g);
	say("8 renamed", g);
	clr(g);
	{ short dt[2]; h = Fopen(g, 0); Fdatime(dt, (short)h, 0); dt[1] ^= 1; Fdatime(dt, (short)h, 1); Fclose((short)h); }
	say("9 Fdatime set", g);
	Fattrib(g, 1, 0x20); say("10 Fattrib set", g);
	Fdelete(g);
	nf_debug("ARCH done\n");
	return 0;
}
