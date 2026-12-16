/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * ui.h - EBackup's GEM interface: one window (EFTP's, two panes): the
 * backup sets on the left, the chosen set compared with its last backup on
 * the right, a toolbar above, the status line and the progress bar below.
 * A menu bar, dialogs built in code (common's dlgbuild and settings),
 * right-click menus. The words are the design's and those decided on
 * 8 Dec 2026 (CLAUDE.md).
 */
#ifndef UI_H
#define UI_H

#include "tos.h"
#include "gem.h"
#include "../src/store.h"
#include "../src/xfer.h"
#include "../src/restore.h"

typedef struct { short x, y, w, h; } GRECT;

typedef struct WIN WIN;
struct WIN {
	short pane;			/* 1: a pane of the main window */
	GRECT box;			/* its whole area, header and scroll bar included */
	short h;			/* AES handle (unused for panes) */
	char title[160];
	char info[120];
	GRECT work;
	long top;			/* first visible line */
	long total;			/* lines of content */
	short line_h;			/* pixels per line */
	short head_h;			/* fixed pixels above the scrolled lines */
	void (*draw)(WIN *w, GRECT *clip);
	void (*click)(WIN *w, short mx, short my, short clicks, short kstate);
	int  (*key)(WIN *w, short kstate, short key);	/* 1 = handled */
	void (*rclick)(WIN *w, short mx, short my);	/* right button: context menu */
	void (*hclick)(WIN *w, short mx, short my);	/* a click on its title bar */
	void (*resized)(WIN *w);
	int  (*tip)(WIN *w, short mx, short my, char *out, int size);
};

/* screen and font */
extern short vdi_h, cw, ch, scr_w, scr_h, desk_x, desk_y, desk_w, desk_h, planes;
extern short gl_wchar, gl_hchar;	/* the AES's system font cell (menus, dialogs) */
extern short ap_id;

/* the window (win.c) */
extern WIN w_sets, w_files;
extern short main_h;
extern short main_iconified;
void icon_window(GRECT *area);
void main_open(void);
void main_close(void);
void main_info_line(const char *s);		/* the AES's info line: the Gateway's state */
void main_status(const char *s, short pc);	/* the status line and its bar (0..PB_FULL, -1 none) */
short main_status_cols(void);		/* the characters the status line shows */
void win_title(WIN *w, const char *title);
void win_info(WIN *w, const char *info);
void win_redraw(WIN *w, GRECT *area);
void win_redraw_lines(WIN *w, long first, long n);
void win_redraw_area(GRECT *area);
void win_redraw_msg(const short *msg);
void win_redraw_all(void);
void win_batch(int on);
void win_sliders(WIN *w);
void win_scroll_to(WIN *w, long top);
void win_ensure_visible(WIN *w, long line);
long win_rows(WIN *w);
void win_clip_rows(WIN *w, const GRECT *clip, long *first, long *end);
short text_x(short x);
short win_x0(WIN *w);
short win_cols(WIN *w);
void win_message(short *msg);
void win_show(void);
int win_drawn(void);
int win_hidden(void);
WIN *win_focused(void);
int  win_is_top(void);
int  win_mouse(short mx, short my, short button, short clicks, short kstate);
void win_redraw_steady(WIN *w, GRECT *area);
void win_pressing(int on);
void win_hover(short mx, short my);
void win_focus(WIN *w);
void win_relayout(void);
WIN *win_at(short mx, short my);
int  win_tip(short mx, short my, char *out, int size);
void toolbar_redraw(void);
int  toolbar_pending(void);		/* a button still to draw again (one a turn) */
int  toolbar_stop_hit(short mx, short my);
extern int running;				/* a job (backup, compare, restore) is going */

/* drawing (draw.c, EFTP's) */
#define TX_BOLD     1
#define TX_INVERSE  2
#define TX_RIGHT    4
#define TX_LIGHT    8
#define TX_LTR     16
#define TX_DIM     TX_LIGHT
#define HEB_ATARI 0
#define HEB_ISO   1
#define HEB_DOS   2
#define HEB_ATARI_PLACES HEB_ATARI	/* the system font keeps Hebrew at the Atari's places */
void fill(GRECT *r, short color);
void fill_forget(void);
void text_forget(void);			/* text_at's mode and colour to be set again (another set them) */
extern short text_pen;
extern short text_ground;
#define text_pen_at(p, x, y, s, n, cols, fl) \
	do { text_pen = (p); text_at(x, y, s, n, cols, fl); text_pen = 1; } while (0)
void clip_on(GRECT *r);
void clip_off(void);
void bold_at(short x, short y, const char *s, short n, short cols, short flags, short bg);
void bold_forget(void);
void *st_ram(long n);
void text_at(short x, short y, const char *s, long n, short cols, short flags);
long wrap_text(const char *s, long n, short width, long *breaks, long max);	/* where each row begins */
void hline(short x1, short x2, short y);
void frame(GRECT *r, short color);
void line_col(short x1, short y1, short x2, short y2, short color);
short line_rtl(const char *s, long n);
void heb_font_map(char *s, long n, short where);
void draw_folder(short x, short y, short inverse);
void draw_file(short x, short y, short inverse);
void draw_drive(short x, short y, short inverse);
void draw_arrow(short x, short y, short w, short h, int dir, short color);

/* the panes: the sets (sets.c) and the compared files (files.c) */
void sets_init(void);
void sets_reload(void);			/* the sets from store.c again */
BSET *sets_chosen(void);		/* the set chosen in the left pane, or 0 */
void sets_choose(BSET *s);		/* chosen, as a click would */
void files_init(void);
void files_show(const SCAN *s, const MANIFEST *m);	/* a compare's result; 0, 0 empties it */
long files_selected(void);		/* compared files selected (Restore takes them) */
void files_select_all(void);
void files_title(const char *name);	/* the pane's new name, drawn at the next turn */
int  files_pending(void);		/* files_tick has something to draw */
int  files_tick(void);			/* the emptied pane drawn, a turn after: 1 if it drew */
long files_picked(const char **paths, long max);	/* the selected rows' paths (a folder's ends in "\\") */
const char *files_here(void);		/* the folder the pane shows, "C:\\DOCS\\"; "" the top */
void files_counts(char *text);		/* /v1/counts' answer (taken over): the Ver. column; 0 none */

/* the jobs (job.c): Back up now, Compare, Restore, run a step a turn */
int  job_can(short cmd);		/* the command can start (no job running, a set chosen...) */
void job_start(short cmd);		/* C_BACKUP, C_COMPARE */
void job_step(void);			/* the main loop's turn, while running */
void job_stop(void);			/* stopped, run to its end */
int  job_remote(void);			/* the job running is EBACKUP.ACC's (ebtwin.h): its EB_STATE drives it */
int  job_message(const short *msg);	/* an EB_STATE (1: taken), from the main loop */
void job_gateway_line(void);		/* the info line: the Gateway asked (3 s at most) */
void job_about_line(char *out, int n);	/* "3 sets  ·  412 MB on the Gateway" */
short job_percent(void);		/* the job running's per cent, -1 none */
void job_info(void);			/* the info line again, nothing asked */
void job_at_start(void);		/* the sets due at the start, from now */
int  job_start_due(void);		/* the next of them started: 1; a question to the Gateway asked: 2 */
RESTORE *job_restore_slot(void);	/* the Restore job.c runs, to fill (rs_begin, rs_add) */
void job_restore(BSET *s, const char *where);	/* run it ("Restored 3 files to WHERE") */
/* a set's request url: the Gateway's (http://ADDRESS:PORT/v1/WHAT) or its folder's on a drive
   (file:D:\BACKUP/v1/WHAT, src/localgate.h), a and s added */
void set_url(const BSET *s, const char *what, char *url, long size);
#include "ebwords.h"
void restore_start(void);		/* Restore...: what is chosen, its versions, the dialog */

/* dialogs (dialogs.c) */
short run_open(OBJECT *t);		/* a dialog opened once (dlg_open), drawn as common draws it */
short run_do(OBJECT *t, short start, short cancel);	/* its dlg_do, as dlg_modal's answer */
int  dlg_settings(void);
int  dlg_set(BSET *s, int is_new);	/* the Backup set dialog: 1 OK */
void dlg_about(void);
void about_ready(void);
void dlg_shortcuts(void);
#include "alert.h"

/* menu commands (main.c): the menu bar decided 8 Dec 2026 */
enum {
	C_NONE, C_ABOUT, C_QUIT, C_SELALL,
	C_BACKUP, C_COMPARE, C_RESTORE, C_STOP, C_NEWSET, C_EDITSET, C_DELSET,
	C_SETTINGS, C_FONT, C_LOG, C_HELP, C_KEYS
};
void ui_command(short cmd);
void menu_update(void);

#include "popup.h"

/* font.c: the system font */
void font_apply(void);
void font_sys_push(void);
void font_sys_pop(void);
void font_on(short h);
void font_reselect(void);
void font_menu(void);			/* Options > Font... (font.c) */
const char *main_prog_dir(void);	/* EBACKUP.PRG's folder */
#define HM_MAP     0
#define HM_UNICODE 1
#define HM_SYSTEM  2
extern short heb_mode;
extern unsigned short heb_idx[27];

/* main.c */
void busy(int on);
void ui_poll(void);
void keys_flush(void);
#include "hebkey.h"
void main_badge_later(int erase);
void main_badge_now(void);
void size_str(unsigned long n, char *out, int size);	/* "980 bytes", "12 KB", "1.4 MB", "3.2 GB" */
void size_kb_str(unsigned long kb, char *out, int size);	/* the same from KB */

#define K_ALT 0x08
#define KEY_SCAN(k)  (((unsigned short)(k)) >> 8)
#define KEY_ASCII(k) ((unsigned char)((k) & 0xff))

#endif
