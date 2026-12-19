# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
# EBackup - backs up the folders and files of any Atari to the Gateway.
#
#   make            binary/ebackup.prg, for every ST, STE, TT and Falcon, and
#                   binary/firebee/ebackup.prg, the FireBee's (a stock m68k ELF
#                   cross compiler: apt install gcc-m68k-linux-gnu; no MiNTLib,
#                   common/tools/elf2tos.py writes the TOS header)
#   make test       the backup engine built for this computer and its tests,
#                   then backupgate's (gatetest)
#   make gatetest   backupgate's tests (gate/), on gateway/'s aeragate.py
#   make help       binary/ebackup.hyp from docs/GUIDE.md (needs hcp:
#                   common/tools/build-hcp.sh builds it)
#   make dist       a release's two zips in dist/
#
# binary/ and dist/ are what make builds, never committed. The code EBackup
# shares with the other AERA programs is in common/, a git subtree of
# github.com/whomper/AERA-Atari: change it there, then tools/sync-common.sh.
# gateway/ is AERA-Gateway's, read-only (tools/sync-gateway.sh).

CROSS   ?= m68k-linux-gnu-
CC      := $(CROSS)gcc
GCCINC  := $(shell $(CC) -print-file-name=include 2>/dev/null)
CFLAGS  := -m68000 -Os -fomit-frame-pointer -ffreestanding -fno-builtin \
           -fno-pic -fno-pie -fno-tree-loop-distribute-patterns -fno-store-merging -fdisable-tree-bswap \
           -fno-asynchronous-unwind-tables -Wall -Wno-pointer-sign \
           -nostdinc -isystem $(GCCINC) -Icommon/atari/include \
           -Isrc -Icommon/src -Icommon/atari -Iui -Icommon/ui
# each function and variable in a section of its own, and the link leaves
# out those nothing uses (guidelines, the 68000 machines)
# the program's dialog flags: common's dialogs drawn by the CPU on an ST (a program, never an accessory), one
# click asked of the AES (click.c), the file dialog's folder mode (Add folder..., To a folder...), as EFTP's and
# EConvert's; the accessory's build leaves them out (APPCF= there, as EMail check's). Set before CFLAGS reads it
# (:= expands at once)
APPCF   ?= -DDLG_CPU -DDLG_CLICK -DFP_FOLDERS
CFLAGS  += -ffunction-sections -fdata-sections $(APPCF)
LDFLAGS := -m68000 -nostdlib -static -no-pie -Wl,--emit-relocs -Wl,-T,common/atari/link.ld \
           -Wl,--build-id=none -Wl,-z,noexecstack -Wl,--no-warn-rwx-segments -Wl,--gc-sections

# the engine (src/, no GEM: also built for this computer), the Atari runtime
# and the GEM side; the lists grow with phase 1
CORE    := manifest scan store xfer restore localgate sched crc32 http conn inflate tls_none util dirlist futil
ATARI   := libc tos gem fs_tos dirread plat_tos net_tos sting crash bigbuf tosflush
UI      := main win draw font colours sets files job dialogs versions about ebwords \
           text panebar arrowed click iconify offdraw offpage dialog popup mbar aboutbox aboutline alert field \
           clip clipedit dd hebkey tooltip progbar theme help av notify settings dlgbuild filepick fsel bidi fontsel \
           cpucheck

OBJDIR  := build
OBJS    := $(OBJDIR)/crt0.o $(OBJDIR)/sting_s.o $(OBJDIR)/crash_s.o $(OBJDIR)/nf.o $(addprefix $(OBJDIR)/,$(addsuffix .o,$(CORE) $(ATARI) $(UI)))
HDRS    := $(wildcard src/*.h atari/*.h ui/*.h common/src/*.h common/atari/*.h common/atari/include/*.h common/ui/*.h)

all: binary/ebackup.prg binary/ebackup.acc binary/firebee/ebackup.prg binary/firebee/ebackup.acc

# EBACKUP.ACC, "E-Backup" (ui/ebackacc.c, phase 2): the accessory that runs the schedule. The backup engine
# with EMail check's frame (its own few drawing calls for the shared About box and dialogs), its own objects
# (build/acc) without the program's dialog flags, each function in a section of its own so the linker leaves
# out what it never calls; a stack of 16 KB
ACCDIR  := build/acc
ACCOBJ  := sting_s nf manifest scan store xfer localgate sched crc32 http conn inflate tls_none util dirlist futil tosflush \
           libc tos gem fs_tos dirread plat_tos net_tos sting bigbuf \
           ebackacc ebwords notify aboutline aboutbox av alert dialog dlgbuild accmem bgwork twin busy field clip clipedit \
           text click cpucheck crash crash_s bidi
binary/ebackup.acc: FORCE | binary
	$(MAKE) --no-print-directory OBJDIR=$(ACCDIR) APPCF= $(ACCDIR)/ebackacc.elf
	PRGFLAGS=7 python3 common/tools/elf2tos.py $(ACCDIR)/ebackacc.elf $@
$(OBJDIR)/ebackacc.elf: $(OBJDIR)/crt0acc.o $(addprefix $(OBJDIR)/,$(addsuffix .o,$(ACCOBJ))) $(OBJDIR)/version.o \
		common/atari/link.ld
	$(CC) $(LDFLAGS) -o $@ $(OBJDIR)/crt0acc.o $(addprefix $(OBJDIR)/,$(addsuffix .o,$(ACCOBJ))) $(OBJDIR)/version.o -lgcc
$(OBJDIR)/crt0acc.o: common/atari/crt0.S | $(OBJDIR)
	$(CC) -m68000 -DSTACK_SIZE=16384 -c -o $@ $<

# EBackup's icon for the desktop: icons/, ui/icon*.h and docs/icon*.png from common/icons/EBACKUP.txt (the family's,
# guideline 5.5; drawn in AERA-Atari, decided 8 Dec 2026), committed; a release carries icons/
icons:
	python3 common/tools/appicon.py EBACKUP --rsc icons/EBACKUP.RSC --rscnv icons/EBACKNV.RSC --icn icons/EBACKUP.ICN --mask icons/EBACKMK.ICN --headers ui --docs docs

binary/ebackup.prg: $(OBJDIR)/ebackup.elf common/tools/elf2tos.py | binary
	PRGFLAGS=7 python3 common/tools/elf2tos.py $< $@

# the version: VERSION holds the last release (major.minor) and the build
# never writes it; tools/bump.py starts a release
VERSION_STR := $(shell cat VERSION)
$(OBJDIR)/version.c: FORCE | $(OBJDIR)
	@printf '/* written by the Makefile: do not edit */\nconst char app_version[] = "%s";\n' "$(VERSION_STR)" > $@.new
	@if cmp -s $@.new $@; then rm $@.new; else mv $@.new $@; fi
FORCE:
.PHONY: FORCE
$(OBJDIR)/version.o: $(OBJDIR)/version.c
	$(CC) $(CFLAGS) -c -o $@ $<

$(OBJDIR)/ebackup.elf: $(OBJS) $(OBJDIR)/version.o common/atari/link.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$@.map -o $@ $(OBJS) $(OBJDIR)/version.o -lgcc

$(OBJDIR)/%.o: src/%.c $(HDRS) | $(OBJDIR)
	$(CC) $(CFLAGS) -c -o $@ $<
$(OBJDIR)/%.o: ui/%.c $(HDRS) | $(OBJDIR)
	$(CC) $(CFLAGS) -c -o $@ $<
$(OBJDIR)/%.o: common/src/%.c $(HDRS) | $(OBJDIR)
	$(CC) $(CFLAGS) -c -o $@ $<
$(OBJDIR)/%.o: atari/%.c $(HDRS) | $(OBJDIR)
	$(CC) $(CFLAGS) -c -o $@ $<
$(OBJDIR)/%.o: common/atari/%.c $(HDRS) | $(OBJDIR)
	$(CC) $(CFLAGS) -c -o $@ $<
$(OBJDIR)/%.o: common/ui/%.c $(HDRS) | $(OBJDIR)
	$(CC) $(CFLAGS) -c -o $@ $<
$(OBJDIR)/crt0.o: common/atari/crt0.S | $(OBJDIR)
	$(CC) -m68000 -c -o $@ $<
$(OBJDIR)/sting_s.o: common/atari/sting.S | $(OBJDIR)
	$(CC) -m68000 -c -o $@ $<
$(OBJDIR)/crash_s.o: common/atari/crash.S | $(OBJDIR)
	$(CC) -m68000 -c -o $@ $<
$(OBJDIR)/nf.o: common/atari/nf.S | $(OBJDIR)
	$(CC) -m68000 -c -o $@ $<

# tests/hatari/archbit.py's probe: what TOS's own GEMDOS does with the
# archive bit (FA_ARCHIVE, 0x20) on a real FAT disk
$(OBJDIR)/archbit.prg: tests/atari/archbit.c $(OBJDIR)/crt0.o $(OBJDIR)/nf.o $(OBJDIR)/libc.o $(OBJDIR)/tos.o $(OBJDIR)/gem.o
	$(CC) $(CFLAGS) -c -o $(OBJDIR)/archbit.o $<
	$(CC) $(LDFLAGS) -o $(OBJDIR)/archbit.elf $(OBJDIR)/crt0.o $(OBJDIR)/archbit.o $(OBJDIR)/gem.o \
		$(OBJDIR)/tos.o $(OBJDIR)/libc.o $(OBJDIR)/nf.o -lgcc
	python3 common/tools/elf2tos.py $(OBJDIR)/archbit.elf $@

# the engine on this computer, under AddressSanitizer: src/ and the
# common/src files it takes, against tests/host/fakefs.c's file system
HOSTCC     ?= cc
HOSTCFLAGS := -O1 -g -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare \
              -Isrc -Icommon/src -Itests/host -fsanitize=address,undefined
HOSTSRC    := $(foreach m,$(CORE),$(firstword $(wildcard src/$(m).c common/src/$(m).c))) tests/host/fakefs.c \
              tests/host/plat_posix.c
$(OBJDIR)/unit: tests/host/unit.c $(HOSTSRC) $(HDRS) tests/host/fakefs.h | $(OBJDIR)
	$(HOSTCC) $(HOSTCFLAGS) -o $@ tests/host/unit.c $(HOSTSRC)

# make itest: the engine against a real backupgate, on a port and a store of
# its own (tests/itest.py starts it); and the same against a folder on a
# drive (src/localgate.c), which make test runs too
$(OBJDIR)/itest: tests/host/itest.c $(HOSTSRC) $(HDRS) tests/host/fakefs.h | $(OBJDIR)
	$(HOSTCC) $(HOSTCFLAGS) -o $@ tests/host/itest.c $(HOSTSRC)
itest: $(OBJDIR)/itest
	$(OBJDIR)/itest local
	python3 tests/itest.py $(OBJDIR)/itest

# what make test runs: the engine's tests, backupgate's tests, and where the cross compiler is
# here, the 68000 build checked for odd word and long accesses (common's
# oddaccess.py). It needs no cross compiler (CI's test job has none; its
# Atari build job builds the program)
test: $(OBJDIR)/unit $(OBJDIR)/itest gatetest
	$(OBJDIR)/unit
	$(OBJDIR)/itest local
	@if command -v $(CC) >/dev/null 2>&1; then \
	  $(MAKE) --no-print-directory binary/ebackup.prg && python3 common/tools/oddaccess.py $(OBJDIR)/ebackup.elf; \
	else echo "no $(CC) here: the 68000 checks are the Atari build's"; fi

# backupgate, the Gateway's backup service (gate/; AERA-Gateway takes it
# with its tools/sync-backup.sh), against gateway/'s aeragate.py
gatetest:
	@if ls gate/test_*.py >/dev/null 2>&1; then \
	  PYTHONPATH=gateway python3 -m unittest discover -s gate -p 'test_*.py'; \
	else echo "gate/: no tests yet"; fi

binary $(OBJDIR):
	mkdir -p $@

# make build/prof/EBACKUP.PRG: the speed rig's build (tests/hatari/speed.py), which reports each stretch of
# PROFILE ms or more between event calls to Hatari's console (common/atari/gem.c, AESGAP, AESSTART). Only gem.c
# is built again with AES_PROFILE; the rest is the shipped build's objects
PROFILE ?= 20
PROFOBJS := $(patsubst $(OBJDIR)/gem.o,$(OBJDIR)/prof/gem.o,$(OBJS))
$(OBJDIR)/prof/gem.o: common/atari/gem.c $(HDRS)
	mkdir -p $(OBJDIR)/prof
	$(CC) $(CFLAGS) -DAES_PROFILE=$(PROFILE) -c -o $@ $<
$(OBJDIR)/prof/ebackup.elf: $(PROFOBJS) $(OBJDIR)/version.o common/atari/link.ld
	$(CC) $(LDFLAGS) -o $@ $(PROFOBJS) $(OBJDIR)/version.o -lgcc
$(OBJDIR)/prof/EBACKUP.PRG: $(OBJDIR)/prof/ebackup.elf common/tools/elf2tos.py
	PRGFLAGS=7 python3 common/tools/elf2tos.py $< $@

# make OBJDIR=build/acc APPCF= build/acc/prof/EBACKUP.ACC: the accessory in the speed rig's build (tests/hatari/accspeed.py),
# gem.c alone built with AES_PROFILE as the program's
ACCPROFOBJS := $(patsubst $(ACCDIR)/gem.o,$(ACCDIR)/prof/gem.o,$(addprefix $(ACCDIR)/,$(addsuffix .o,$(ACCOBJ))))
$(ACCDIR)/prof/ebackacc.elf: $(ACCDIR)/crt0acc.o $(ACCPROFOBJS) $(ACCDIR)/version.o common/atari/link.ld
	$(CC) $(LDFLAGS) -o $@ $(ACCDIR)/crt0acc.o $(ACCPROFOBJS) $(ACCDIR)/version.o -lgcc
$(ACCDIR)/prof/EBACKUP.ACC: $(ACCDIR)/prof/ebackacc.elf common/tools/elf2tos.py
	PRGFLAGS=7 python3 common/tools/elf2tos.py $< $@

# make build/nokeep/EBACKUP.PRG: the profiled build reading as the accessory does on a single-tasking TOS, each
# read opening its file and seeking (fs_keep_open left 0): tests/hatari/bigfile_test.py times that way of reading
NKOBJS := $(patsubst $(OBJDIR)/main.o,$(OBJDIR)/nokeep/main.o,$(PROFOBJS))
$(OBJDIR)/nokeep/main.o: ui/main.c $(HDRS)
	mkdir -p $(OBJDIR)/nokeep
	$(CC) $(CFLAGS) -DEB_TEST_NO_KEEP -c -o $@ $<
$(OBJDIR)/nokeep/ebackup.elf: $(NKOBJS) $(OBJDIR)/version.o common/atari/link.ld
	$(CC) $(LDFLAGS) -o $@ $(NKOBJS) $(OBJDIR)/version.o -lgcc
$(OBJDIR)/nokeep/EBACKUP.PRG: $(OBJDIR)/nokeep/ebackup.elf common/tools/elf2tos.py
	PRGFLAGS=7 python3 common/tools/elf2tos.py $< $@

# the FireBee edition (every app native on the FireBee, decided 22 Nov 2026; the guidelines, 7.4): every object
# of ebackup.elf built again as ColdFire code (-mcpu=5475) by common's mkfirebee.py, from these very rules
binary/firebee/ebackup.prg: $(OBJDIR)/ebackup.elf common/tools/mkfirebee.py common/atari/cpucheck_cf.S common/atari/ll64.c
	mkdir -p binary/firebee
	python3 common/tools/mkfirebee.py --elf $(OBJDIR)/ebackup.elf $@
# and EBACKUP.ACC the same way (as EMail's EMAILCHK.ACC), from build/acc's rules
binary/firebee/ebackup.acc: binary/ebackup.acc common/tools/mkfirebee.py common/atari/cpucheck_cf.S common/atari/ll64.c
	mkdir -p binary/firebee
	python3 common/tools/mkfirebee.py --elf $(ACCDIR)/ebackacc.elf --make 'OBJDIR=$(ACCDIR) APPCF=' \
		--outdir $(OBJDIR)/cfacc/ --prgflags 7 $@

# a release is two packages and nothing else, the same names in both (the guidelines, 7.4): dist/ebackup-x.y.zip
# for the ST, STE, TT and Falcon, and dist/ebackup-x.y-firebee.zip with the FireBee's ebackup.prg and
# ebackup.acc. Every name in lowercase (6.6), the icons' too, in icons/. No TLS files: EBackup makes no TLS
# connection
ICONS   := icons/EBACKUP.RSC icons/EBACKNV.RSC icons/EBACKUP.ICN icons/EBACKMK.ICN
dist: all help
	rm -rf dist
	mkdir -p dist/zip/icons dist/zipfb/icons
	cp binary/ebackup.prg binary/ebackup.acc binary/ebackup.hyp binary/ebackup.ref dist/zip/
	cp binary/firebee/ebackup.prg binary/firebee/ebackup.acc binary/ebackup.hyp binary/ebackup.ref dist/zipfb/
	for f in $(ICONS); do l=$$(basename $$f | tr A-Z a-z); cp $$f dist/zip/icons/$$l; cp $$f dist/zipfb/icons/$$l; done
	cd dist/zip && zip -q -9 -r ../ebackup-$(VERSION_STR).zip .
	cd dist/zipfb && zip -q -9 -r ../ebackup-$(VERSION_STR)-firebee.zip .
	rm -rf dist/zip dist/zipfb

clean:
	rm -rf $(OBJDIR) binary dist

# make shots: the showcase pictures (the guidelines' 1.5) taken again in Hatari, the reference configuration,
# and copied to docs/ (tests/hatari/shots.py); they go to the branch shots for approval, never straight to main
shots: binary/ebackup.prg
	python3 tests/hatari/shots.py $(OBJDIR)/shots --keep

.PHONY: all test itest gatetest clean icons aranym help dist shots

# the help file for ST-Guide and HypView, from docs/GUIDE.md, with the family's front page (guidelines 4.3,
# common/tools/helpfront.py, from docs/front.json); needs hcp (common/tools/build-hcp.sh builds it):
# make help HCP=/path/to/hcp
HCP     ?= hcp
help: binary/ebackup.hyp
binary/ebackup.hyp: docs/GUIDE.md common/tools/mkhelp.py VERSION docs/front.json docs/help/WINDOW.IMG \
		common/tools/helpfront.py | $(OBJDIR) binary
	python3 common/tools/mkhelp.py docs/GUIDE.md VERSION $(OBJDIR)/EBACKUP.STG --help-page Keys
	python3 common/tools/helpfront.py page docs/front.json $(OBJDIR)/EBACKUP.STG $(OBJDIR)/EBACKUP.STG
	$(HCP) -o $@ $(OBJDIR)/EBACKUP.STG

# the regression gate's row 5 (decided 8 Dec 2026): MiNT + XaAES on a 32-bit screen in ARAnyM (common's rig;
# apt install aranym): the window, Compare with no Gateway there (its alert), ^Q; shots in build/aranym/shots
aranym: binary/ebackup.prg
	python3 common/tests/aranym/run.py build/aranym binary/ebackup.prg --copy tests/aranym/ebackup.inf --wait 40 \
	  --expect "EBACKUP job compare" --expect "EBACKUP quit" \
	  --steps "shot; click 40 8; wait 2; click 70 28; wait 6; shot; key Return; wait 3; ctrl d; wait 25; shot; key Return; wait 3; shot; ctrl q; wait 8; shot"
