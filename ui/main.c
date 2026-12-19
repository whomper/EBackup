/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * main.c - EBackup: start-up, the menu bar, the event loop, and the
 * commands behind menus, keys and the toolbar. EFTP's ui/main.c, its
 * connecting left out; the menu bar and keys decided 8 Dec 2026.
 *
 * A job (Back up now, Compare, Restore) runs a step a turn from the event
 * loop (job.c), never in one stretch: the loop asks the AES with no wait
 * while one runs, and the network's waits inside a step give the window
 * its turns (pf_idle, ui_poll), as EFTP's transfers do.
 */
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "ui.h"
#include "tosflush.h"
#include "offpage.h"
#include "panebar.h"
#include "colours.h"
#include "conn.h"
#include "http.h"
#include "../src/plat.h"
#include "util.h"
#include "crash.h"
#include "help.h"
#include "av.h"
#include "dd.h"
#include "aboutbox.h"
#include "mbar.h"
#include "dialog.h"
#include "notify.h"
#include "tooltip.h"

extern const char app_version[];

short vdi_h, cw, ch, scr_w, scr_h, desk_x, desk_y, desk_w, desk_h, planes;
short gl_wchar, gl_hchar;
short ap_id;
static short quit;
static char prog_dir[200];		/* EBACKUP.PRG's folder: help, log, CRASH.LOG */

const char *main_prog_dir(void)
{
	return prog_dir;
}

/* ---------------- help ---------------- */

static void help_key_pressed(void)
{
	if (help_key(prog_dir, "ebackup.hyp", 0, "Keys"))
		dlg_shortcuts();
}

/* ---------------- menu ---------------- */

/* the menu bar (decided 8 Dec 2026): one window, so no Window menu and
   File lists Quit alone (MENUS 1.5); Options has no Font... and no Direct
   connection (EBackup reaches only the Gateway) */
static const MBAR_ITEM m_desk[] = {
	{ "About EBackup...", 0, C_ABOUT },
	{ 0, 0, 0 }
};
static const MBAR_ITEM m_file[] = {
	{ "Quit", "^Q", C_QUIT },
	{ 0, 0, 0 }
};
static const MBAR_ITEM m_edit[] = {
	{ "Select all", "^A", C_SELALL },
	{ 0, 0, 0 }
};
static const MBAR_ITEM m_backup[] = {
	{ "Back up now", "^B", C_BACKUP },
	{ "Compare", "^D", C_COMPARE },
	{ "Restore...", "^R", C_RESTORE },
	{ "Stop", "Undo", C_STOP },
	{ "-", 0, 0 },
	{ "New set...", "^N", C_NEWSET },
	{ "Edit set...", "^I", C_EDITSET },
	{ "Delete set...", "Del", C_DELSET },
	{ 0, 0, 0 }
};
/* Settings, Font, a line, the ticks (MENUS 1.5; Font decided 9 Dec 2026, as EFTP's) */
static const MBAR_ITEM m_opts[] = {
	{ "Settings...", "^,", C_SETTINGS },
	{ "Font...", 0, C_FONT },
	{ "-", 0, 0 },
	{ "Write a log", 0, C_LOG },
	{ 0, 0, 0 }
};
static const MBAR_ITEM m_help[] = {
	{ "EBackup help", "Help", C_HELP },
	{ "Keys...", 0, C_KEYS },
	{ 0, 0, 0 }
};

static const MBAR_TITLE bar[] = {
	{ " EBackup ", m_desk },
	{ " File ", m_file },
	{ " Edit ", m_edit },
	{ " Backup ", m_backup },
	{ " Options ", m_opts },
	{ " Help ", m_help },
	{ 0, 0 }
};

static MBAR mb;

/* the entries' objects, found once; their states changed in the tree
   itself (EFTP's way: an AES call an item cost an ST 80 ms a run) */
static short obj_of(short cmd)
{
	static short o[C_KEYS + 1], known;
	if (!known) {
		short c;
		for (c = 0; c <= C_KEYS; c++)
			o[c] = mbar_object(&mb, c);
		known = 1;
	}
	return cmd >= 0 && cmd <= C_KEYS ? o[cmd] : -1;
}

static void enable(short cmd, int on)
{
	short i = obj_of(cmd);
	if (i >= 0) {
		if (on)
			mb.tree[i].ob_state &= ~DISABLED;
		else
			mb.tree[i].ob_state |= DISABLED;
	}
}

static void check(short cmd, int on)
{
	short i = obj_of(cmd);
	if (i >= 0) {
		if (on)
			mb.tree[i].ob_state |= CHECKED;
		else
			mb.tree[i].ob_state &= ~CHECKED;
	}
}

static void command(short cmd);
static int shortcut(short kstate, short key);
static void wait_release(void);

/* every item as job_can says (D19: while a job runs, what would start
   another is greyed; Stop is on) */
void menu_update(void)
{
	const MBAR_TITLE *t;
	const MBAR_ITEM *it;
	for (t = bar; t->title; t++)
		for (it = t->items; it->text; it++)
			if (it->cmd)
				enable((short)it->cmd, job_can((short)it->cmd));
	check(C_LOG, opt.log);
}

/* ---------------- status and helpers ---------------- */

void busy(int on)
{
	graf_mouse(on ? BUSYBEE : ARROW, 0);
}

static void set_logging(void)
{
	conn_log_flush();
	if (opt.log)
		path_join(conn_logfile, sizeof(conn_logfile), prog_dir, "ebackup.log");
	else
		conn_logfile[0] = 0;
}

static void hebrew_changed(void)
{
	main_badge_later(!hebrew_kbd);
}

static void notify_show(short id, short button)
{
	(void)id;
	if (button == 1)
		win_show();
}

/* ---------------- staying alive during a job ----------------
 * A step's network wait (http.c through conn.c's pf_idle) comes here:
 * the window is redrawn, and Esc, Undo or the Stop button stop the job. */
static unsigned long esc_quiet_until;

static void handle_poll_event(short which, short *msg, AEVENT *ev)
{
	if ((which & MU_MESAG) && (notify_message(msg) || job_message(msg)))
		which &= ~MU_MESAG;
	if (which & MU_MESAG) {
		switch (msg[0]) {
		case WM_REDRAW:
		case WM_TOPPED:
		case WM_NEWTOP:
		case WM_MOVED:
		case WM_SIZED:
		case WM_FULLED:
		case WM_ICONIFY:
		case WM_UNICONIFY:
		case WM_ALLICONIFY:
		case WM_ARROWED:
		case WM_VSLID:
		case WM_HSLID:
			win_message(msg);
			break;
		case MN_SELECTED:	/* only what a running job allows (Stop) */
			command((short)mbar_command(&mb, msg[4]));
			menu_tnormal(mb.tree, msg[3], 1);
			break;
		case AP_TERM:
			conn_stop = 1;
			quit = 1;
			break;
		default: {
			DROP d;
			dd_message(msg, 0, &d);
			dd_done(&d);
		}
		}
	}
	if (which & MU_KEYBD) {
		short scan = KEY_SCAN(ev->kreturn);
		if (scan == 0x01 || scan == 0x61) {	/* Esc, Undo */
			if (!esc_quiet_until || (long)(pf_ms() - esc_quiet_until) >= 0)
				conn_stop = 1;
		} else if (!main_iconified) {
			WIN *top = win_focused();
			if (!shortcut(ev->kstate, ev->kreturn) && top && top->key)
				top->key(top, ev->kstate, ev->kreturn);
			menu_update();
		}
	}
	if (which & MU_BUTTON) {
		if (toolbar_stop_hit(ev->mx, ev->my))	/* Stop acts on the press (D32) */
			conn_stop = 1;
		else if (!main_iconified) {
			if (win_mouse(ev->mx, ev->my, ev->mbutton, 1, ev->kstate))
				menu_update();
			wait_release();
		}
	}
}

/* after a stop: the keys still waiting go, and Esc and Undo stop nothing for a second */
void keys_flush(void)
{
	short msg[8], n = 0;
	AEVENT ev;
	while (n++ < 32 && (evnt_multi_(MU_KEYBD | MU_TIMER, 1, 1, 1, 0, msg, &ev) & MU_KEYBD))
		;
	esc_quiet_until = pf_ms() + 1000;
}

void ui_poll(void)
{
	short msg[8], which, wait = 0, n = 0, mb, mx, my;
	AEVENT ev;
	/* TOS 1.04's AES, asked with no wait, keeps a key or a press for a later
	   call: asked with 1 ms there (EFTP's finding, 19 Oct 2026) */
	vq_mouse(vdi_h, &mb, &mx, &my);
	if (aes_version() < 0x0200 || Bconstat(2) || (mb & 3))
		wait = 1;
	do {
		which = evnt_multi_(MU_MESAG | MU_KEYBD | MU_BUTTON | MU_TIMER, 1, 1, 1, wait, msg, &ev);
		if (which & ~MU_TIMER)
			handle_poll_event(which, msg, &ev);
	} while ((which & ~MU_TIMER) && ++n < 16);
}

/* waiting for the network (EFTP's idle): while data moves, GEM gets a turn
   every 25 ms on a 68000 (50 left an 8 MHz ST's turn at 115 ms with the
   answer's own work after the wait, 8 Dec 2026), every 10 on a 68020 or
   better (its turns have 50 ms, guidelines 2.2); when nothing moves, a
   short pause */
static long idle_seen = -1;
static unsigned long moved_at, gem_at;

static void idle(void)
{
	short msg[8], which;
	AEVENT ev;
	unsigned long now = pf_ms();
	long bytes = conn_bytes + conn_bytes_out;
	if (bytes != idle_seen) {
		idle_seen = bytes;
		moved_at = now;
	}
	if (now - moved_at < 500) {
		static short gap = -1;
		if (gap < 0)	/* a 68000 or the CPU's _CPU cookie: 0 on a plain ST */
			gap = get_cookie(0x5F435055L) >= 20 ? 10 : 25;
		if (now - gem_at < (unsigned long)gap) {
			while (pf_ms() == now)
				;
			return;
		}
		ui_poll();
		gem_at = pf_ms();
		return;
	}
	which = evnt_multi_(MU_MESAG | MU_KEYBD | MU_BUTTON | MU_TIMER, 1, 1, 1, 5, msg, &ev);
	if (which & ~MU_TIMER)
		handle_poll_event(which, msg, &ev);
}

/* ---------------- commands ---------------- */

static void do_quit(void)
{
	if (running && !job_remote())
		return;		/* (the accessory's backup carries on without the program) */
	quit = 1;
}

void main_closed(void);
void main_closed(void)
{
	do_quit();
}

static void delete_set(void)
{
	BSET *s = sets_chosen();
	if (!s)
		return;
	/* decided 8 Dec 2026: Cancel the default */
	if (s->dest[0] ? alert(2, "[2][Delete the set %s?|Its backups stay in|%s.][ Delete | Cancel ]", s->name,
			       set_where(s)) != 1 :
			 alert(2, "[2][Delete the set %s?|Its backups stay on|the Gateway.][ Delete | Cancel ]", s->name) != 1)
		return;
	set_delete(s);
	store_save();
	sets_reload();
}

static void command(short cmd)
{
	if (!job_can(cmd))
		return;
	switch (cmd) {
	case C_ABOUT: dlg_about(); break;
	case C_QUIT: do_quit(); break;
	case C_SELALL: files_select_all(); break;
	case C_BACKUP:
	case C_COMPARE: job_start(cmd); break;
	case C_RESTORE: restore_start(); break;
	case C_STOP: conn_stop = 1; break;
	case C_NEWSET: {
		BSET *s = set_new();
		if (!s) {
			alert(1, "[1][There are 16 sets already.][ OK ]");
			break;
		}
		if (dlg_set(s, 1)) {
			store_save();
			sets_reload();
		} else {
			set_delete(s);
		}
		break;
	}
	case C_EDITSET:
		if (sets_chosen() && dlg_set(sets_chosen(), 0)) {
			store_save();
			sets_reload();
		}
		break;
	case C_DELSET: delete_set(); break;
	case C_SETTINGS:
		if (dlg_settings()) {
			store_save();
			job_gateway_line();
			win_redraw_all();
		}
		break;
	case C_FONT: font_menu(); break;
	case C_LOG:
		opt.log = !opt.log;
		set_logging();
		store_save();
		break;
	case C_HELP: help_key_pressed(); break;
	case C_KEYS: dlg_shortcuts(); break;
	}
	menu_update();		/* (the toolbar's buttons from the next turn on: toolbar_pending) */
}

void ui_command(short cmd)
{
	command(cmd);
}

/* ---------------- keys ---------------- */

static int shortcut(short kstate, short key)
{
	short scan = KEY_SCAN(key);
	WIN *top = win_focused();
	if (scan == 0x44) {		/* F10: the Hebrew keyboard (5.3) */
		set_hebrew_kbd(!hebrew_kbd);
		return 1;
	}
	if (crash_test(scan))		/* test builds only */
		return 1;
	if (scan == 0x62) {		/* Help */
		if (!running)
			help_key_pressed();
		return 1;
	}
	if (scan == 0x61) {		/* Undo: Stop */
		command(C_STOP);
		return 1;
	}
	/* key_ctrl: a ^key typed while EBackup was busy comes with kstate 0 (3.2) */
	if (key_ctrl(kstate, key)) {
		short cmd = C_NONE;
		switch (scan) {
		case 0x10: cmd = C_QUIT; break;		/* Q */
		case 0x16: cmd = C_QUIT; break;		/* U: closes the one window */
		case 0x1e: cmd = C_SELALL; break;	/* A */
		case 0x30: cmd = C_BACKUP; break;	/* B */
		case 0x20: cmd = C_COMPARE; break;	/* D */
		case 0x13: cmd = C_RESTORE; break;	/* R */
		case 0x31: cmd = C_NEWSET; break;	/* N */
		case 0x17: cmd = C_EDITSET; break;	/* I */
		case 0x33: cmd = C_SETTINGS; break;	/* , */
		}
		if (cmd != C_NONE) {
			command(cmd);
			return 1;
		}
	}
	if (scan == 0x0f) {		/* Tab: the keyboard to the other pane */
		win_focus(top == &w_sets ? &w_files : &w_sets);
		menu_update();
		return 1;
	}
	if (scan == 0x53 && top == &w_sets) {	/* Delete: the chosen set */
		command(C_DELSET);
		return 1;
	}
	return 0;
}

static void wait_release(void)
{
	short mx, my, mb, ks;
	for (;;) {
		graf_mkstate(&mx, &my, &mb, &ks);
		if (!(mb & 3))
			return;
		evnt_timer_(10);
	}
}

/* ---------------- tooltips (common's tooltip.c, D18) ---------------- */

static short hover_x = -1, hover_y = -1;

static int tip_line_rtl(const char *t, short n)
{
	return line_rtl(t, n);
}

static void tip_repaint(const GRECT *r)
{
	GRECT t = *r;
	win_redraw_area(&t);
}

static void quit_step(const char *what)
{
	conn_log("EBACKUP", " -- quit: ", what, (long)strlen(what));
}

/* EBackup crashed and CRASH.LOG is written (common/atari/crash.c) */
static void crash_quit(const char *what)
{
	char a[200];
	graf_mouse(ARROW, 0);
	snprintf(a, sizeof(a), "[3][EBackup has crashed|(%s).|What happened is in|CRASH.LOG, in EBackup's folder.][ Quit ]",
		 what);
	form_alert(1, a);
	if (main_h > 0) {
		wind_close(main_h);
		wind_delete(main_h);
	}
	theme_exit();
	menu_bar(mb.tree, 0);
	v_clsvwk(vdi_h);
	appl_exit();
}

/* "980 bytes", "12 KB", "1.4 MB", "3.2 GB": unsigned, so a whole drive's 2 GB and more (its sign took it below 0,
   16 Dec 2026) */
void size_str(unsigned long n, char *out, int size)
{
	if (n < 1024)
		snprintf(out, size, "%lu bytes", n);
	else if (n < 1024UL * 1024)
		snprintf(out, size, "%lu KB", (n + 512) >> 10);
	else
		size_kb_str(n >> 10, out, size);
}

/* a size given in KB (a Gateway's thousands of MB): "12 KB", "1.4 MB", "3.2 GB" */
void size_kb_str(unsigned long kb, char *out, int size)
{
	unsigned long t;
	if (kb < 1024)
		snprintf(out, size, "%lu KB", kb);
	else if (kb < 1024UL * 1024) {
		t = kb * 10 / 1024;		/* tenths of a MB */
		snprintf(out, size, "%lu.%lu MB", t / 10, t % 10);
	} else {
		t = (kb >> 10) * 10 / 1024;	/* tenths of a GB */
		snprintf(out, size, "%lu.%lu GB", t / 10, t % 10);
	}
}

/* the machine's name, "This Atari's name" at first (decided 8 Dec 2026) */
static const char *machine_name(void)
{
	long mch = get_cookie(0x5F4D4348L);	/* _MCH */
	if (get_cookie(0x5F43465FL))		/* _CF_ */
		return "FireBee";
	switch ((short)(mch >> 16)) {
	case 1: return "STE";
	case 2: return "TT";
	case 3: return "Falcon";
	}
	return "ST";
}

int app_main(void)
{
	short work_out[57], msg[8], d;
	char inf[32];
	AEVENT ev;

	ap_id = appl_init();
	if (ap_id < 0)
		return 1;
	key_state_init();
	notify_init("EBACKUP ");
	notify_ask();
	notify_clicked = notify_show;
	vdi_h = graf_handle(&gl_wchar, &gl_hchar, &d, &d);
	cw = gl_wchar;
	ch = gl_hchar;
	{
		/* the workstation, as EFTP's: 0 is none, said and gone */
		short aes_h = vdi_h, tries;
		long st = (long)Mxalloc(-1L, 0), tt = (long)Mxalloc(-1L, 1), free_kb;
		if (st == -32) {		/* TOS 1.x: no Mxalloc */
			st = (long)Malloc(-1L);
			tt = 0;
		}
		free_kb = ((st > 0 ? st : 0) + (tt > 0 ? tt : 0)) / 1024;
		for (tries = 0; tries < 2; tries++) {
			vdi_h = v_opnvwk_(aes_h, work_out);
			if (vdi_h > 0)
				break;
			evnt_timer_(500);
		}
		if (vdi_h <= 0) {
			char a[200];
			snprintf(a, sizeof(a), "[3][EBackup can't open its screen:|the VDI has no memory for it.|%ld KB were free; the|accessories hold the rest.|Load fewer, or add memory.][ Quit ]",
				 free_kb);
			form_alert(1, a);
			appl_exit();
			return 1;
		}
	}
	scr_w = work_out[0] + 1;
	scr_h = work_out[1] + 1;
	vq_extnd(vdi_h, 1, work_out);
	planes = work_out[4];
	pb_vdi(vdi_h);
	if (!screen_check("EBackup", scr_w)) {
		v_clsvwk(vdi_h);
		appl_exit();
		return 1;
	}
	vst_alignment(vdi_h, 0, 5);
	wind_get(0, WF_WORKXYWH, &desk_x, &desk_y, &desk_w, &desk_h);
	graf_mouse(BUSYBEE, 0);

	str_copy(prog_dir, app_dir(), sizeof(prog_dir));
	if (prog_dir[0] && prog_dir[strlen(prog_dir) - 1] == '\\')
		prog_dir[strlen(prog_dir) - 1] = 0;
	crash_install(prog_dir, "EBackup", app_version);
	help_init();
	av_init("EBACKUP");
	crash_cleanup = crash_quit;
	crash_report = conn_log_append;
	conn_log_size = pf_handle_size;
	/* EBACKUP.INF in the boot drive's root, where phase 2's accessory finds it (6.1) */
	snprintf(inf, sizeof(inf), "%c:\\ebackup.inf", 'A' + boot_drive());
	store_init(inf, machine_name());
	{
		/* where the accessory's Open EBackup finds the program (phase 2) */
		char me[160];
		path_join(me, sizeof(me), prog_dir, "EBACKUP.PRG");
		if (strcmp(opt.program, me) || strcmp(opt.folder, prog_dir)) {
			str_copy(opt.program, me, sizeof(opt.program));
			str_copy(opt.folder, prog_dir, sizeof(opt.folder));
			store_save();
		}
	}
	nf_on = opt.natfeats;
	pf_flush = tos_flush;	/* EBACKUP.INF's rename on its disk at once, under EmuTOS too (futil's hook) */
#ifndef EB_TEST_NO_KEEP
	fs_keep_open = 1;	/* the program's own files: a file read on from read to read, not sought each time */
#endif
	dlg_title = "EBackup";
	dlg_redraw_hook = win_redraw_msg;
	colours_init();
	font_apply();
	offpage_init(vdi_h, scr_w, scr_h, planes, 1024L * 1024);
	hebrew_kbd_hook = hebrew_changed;
	set_logging();
	net_init();
	pf_idle = idle;
	snprintf(http_user_agent, sizeof(http_user_agent), "EBackup/%s (Atari)", app_version);

	sets_init();
	files_init();
	if (mbar_build(&mb, bar, gl_wchar, gl_hchar, scr_w, scr_h)) {
		form_alert(1, "[3][EBackup: not enough memory.][ Quit ]");
		offpage_exit();
		v_clsvwk(vdi_h);
		appl_exit();
		return 1;
	}
	menu_bar(mb.tree, 1);
	graf_mouse(ARROW, 0);

	main_open();
	sets_reload();
	menu_update();
	crash_offer("EBackup", "in EBackup's folder");
	tip_init(tip_repaint);
	tip_rtl = tip_line_rtl;
	evnt_set_m1(1, 0, 0, 1, 1);

	while (!quit) {
		short which, busy_turn;
		evnt_set_m1(1, hover_x, hover_y, 1, 1);
		main_badge_now();
		/* while a job runs, or a drawing waits for its turn, no wait: it comes in the next turn */
		which = evnt_multi_(MU_MESAG | MU_KEYBD | MU_BUTTON | MU_TIMER | MU_M1, 0x101, 3, 0,
				    (running && !job_remote()) || toolbar_pending() || files_pending() ? 0 :
				    job_remote() ? 250 : tip_wait(1000), msg, &ev);
		aes_profile_tag((which & MU_MESAG) ? (msg[0] == WM_REDRAW ? "redraw" : msg[0] == MN_SELECTED ?
				"menu" : "message") : (which & MU_KEYBD) ? "key" : (which & MU_BUTTON) ? "click" :
				(which & MU_M1) ? "hover" : running ? "job" : "timer");
		if ((which & MU_M1) && !main_iconified) {
			short k;
			graf_mkstate(&hover_x, &hover_y, &k, &k);
			win_hover(hover_x, hover_y);
		}
		tip_tick(which, main_iconified ? -1 : hover_x, hover_y, win_tip);
		if ((which & MU_MESAG) && (notify_message(msg) || job_message(msg)))
			which &= ~MU_MESAG;
		if (which & MU_MESAG) {
			const char *va;
			switch (msg[0]) {
			case MN_SELECTED:
				command((short)mbar_command(&mb, msg[4]));
				menu_tnormal(mb.tree, msg[3], 1);
				break;
			case AP_TERM:
				conn_stop = 1;
				quit = 1;
				break;
			default: {
				DROP d;
				switch (dd_message(msg, 0, &d)) {
				case DD_NONE:
					if (av_message(msg, &va) == AV_START)
						win_show();
					else
						win_message(msg);
				}
				dd_done(&d);
			}
			}
		}
		if (main_iconified)
			which &= ~(MU_KEYBD | MU_BUTTON);
		if (which & MU_KEYBD) {
			WIN *top = win_focused();
			if (!shortcut(ev.kstate, ev.kreturn) && top && top->key)
				top->key(top, ev.kstate, ev.kreturn);
			menu_update();
		}
		if (which & MU_BUTTON) {
			short h = wind_find(ev.mx, ev.my), t, dd;
			wind_get(0, WF_TOP, &t, &dd, &dd, &dd);
			if (h > 0 && h != t)
				wind_set(h, WF_TOP, 0, 0, 0, 0);
			if (toolbar_stop_hit(ev.mx, ev.my))
				conn_stop = 1;
			else if (win_mouse(ev.mx, ev.my, ev.mbutton, 1, ev.kstate))
				menu_update();
			wait_release();
		}
		busy_turn = 0;
		if ((which & MU_TIMER) && !running) {
			static short started;
			if (!started) {
				/* the first quiet turn, the window drawn: the Gateway asked
				   (3 s at most), then the sets due at the start */
				started = 1;
				job_gateway_line();
				job_at_start();
				about_ready();
			}
			busy_turn = job_start_due() == 2;	/* a question to the Gateway: this turn's work */
		}
		/* a job's step, and what a key left to draw, in a turn with no key, click or message of its own: a key
		   that starts a job ends its turn there (^D took 125 ms with the first folder read in it, 8 Dec 2026) */
		if ((which & (MU_KEYBD | MU_BUTTON | MU_MESAG)) || busy_turn)
			;
		else if (running)
			job_step();
		else if (toolbar_pending())
			toolbar_redraw();	/* the next button that changed, a turn of its own */
		else
			files_tick();
	}

	busy(1);
	if (running)
		job_stop();
	{
		const char *w = aes_slowest();
		if (*w) {
			char note[200];
			snprintf(note, sizeof(note), "the longest waits: %s", w);
			conn_log("EBACKUP", " -- ", note, (long)strlen(note));
		}
	}
	http_close_all();
	conn_log_flush();
	main_close();
	quit_step("the window closed");
	store_save();
	quit_step("settings saved");
	theme_exit();
	offpage_exit();
	menu_bar(mb.tree, 0);
	av_exit();
	v_clsvwk(vdi_h);
	crash_remove();
	/* for the rigs (NATFEATS=1 alone, guidelines 6.5): the program got to its end, every step of its quit done
	   (row 5's run.py --expect) */
	nf_debug("EBACKUP quit\n");
	appl_exit();
	return 0;
}

/* common's atari/cpucheck.c is main(), and calls app_main(). Two packages
   with the same names in them (guidelines 7.4): the standard EBACKUP.PRG on
   a FireBee says to install the FireBee package, and the FireBee's
   elsewhere the opposite */
const long cpu_need = 0;
#ifdef __mcoldfire__
const char cpu_alert[] = "[3][EBACKUP.PRG is for the FireBee.|On an ST, a TT or a Falcon,|install EBackup's standard|package.][ Quit ]";
#else
const char cpu_alert[] = "";
const char cpu_cf_alert[] = "[3][EBACKUP.PRG is for the ST, TT|and Falcon. On the FireBee,|install EBackup's FireBee|package.][ Quit ]";
#endif
