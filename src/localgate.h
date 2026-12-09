/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * localgate.h - a backup set kept in a folder on a drive of the Atari's own
 * (a second partition, a USB or CF card) rather than on the Gateway
 * (decided 9 Dec 2026). It answers the requests backupgate answers
 * (gate/backupgate.py's docstring), so the engine (xfer.c, restore.c) and
 * the window ask both the same way: gate_request() sends a base of
 * "http://..." to common's http.c, and "file:D:\BACKUP" here.
 *
 * FAT has no hard links, so a drive keeps its versions the other way round
 * from the Gateway (decided 9 Dec 2026): the newest as plain files, and for
 * each older version only the copies the next one changed or deleted,
 * moved there with Frename (the same drive: a rename, no copy). In the
 * folder chosen, every name 8.3:
 *
 *   EBACKUP.IDX              a line a set: DIR TAB Atari TAB set
 *   DIR\VERSIONS             a line a version, oldest first:
 *                            number TAB name TAB files TAB bytes
 *   DIR\LATEST\C\DOCS\X.TXT  the newest version's files, as they were
 *   DIR\V\00000003\C\...     version 3's copies of what version 4 changed
 *   DIR\M\00000003.MAN       version 3's list of files (backupgate's form)
 *   DIR\NEW\C\...            a backup under way; SAFE.NEW, LIST.NEW
 *   DIR\COMMIT.NEW           the new version's list, written before its
 *                            files move: a commit cut short (the power
 *                            gone) is finished at the next begin
 *
 * A file of version k is in the first V\j (j from k on) that has it, else in
 * LATEST. Removing the oldest version removes its V folder and list alone.
 *
 * A request runs to its end in the call (the disk answers at once); long
 * ones (a commit, a Compare's counts) give the machine its turns through
 * pf_idle as http.c's waits do. No GEM here: built for this computer too.
 */
#ifndef EB_LOCALGATE_H
#define EB_LOCALGATE_H

#include "http.h"

/* http.c's http_request, for either kind of base */
int gate_request(const HTTPREQ *q, SBUF *body, long max, HTTPRESP *rs, char *err, int errlen);

/* the local store's answer to q (its url "file:FOLDER/v1/..."): as http_request */
int lg_request(const HTTPREQ *q, SBUF *body, long max, HTTPRESP *rs, char *err, int errlen);

/* is base (or a url) a folder's? */
int lg_is_local(const char *url);

#endif
