/* See LICENSE file for copyright and license details. */
#include <ctype.h>
#include <dirent.h>
#include <fcntl.h>
#include <locale.h>
#include <poll.h>
#include <pwd.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <X11/XKBlib.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xft/Xft.h>
#include <X11/keysym.h>

#include "drw.h"
#include "greetd.h"
#include "session.h"
#include "util.h"

#define BACKGROUNDS_SYS "/usr/local/share/dwm-greeter/backgrounds"
#define STATE_SYS       "/var/lib/greetd/dwm-greeter-state"
#define STATE_PREVIEW   "/tmp/dwm-greeter-state"

#define MAX_SESSIONS 32
#define MAX_THEMES   32
#define MAX_USERS    32

typedef struct {
	char name[128];
	char png[512];
	char bg[8];
	char fg[8];
	char border[8];
	char accent[8];
	char on_accent[8];
	char st_bg[8];
	char st_fg[8];
	char error[8];
} Theme;

static Session sessions[MAX_SESSIONS];
static int nsessions;

static Theme themes[MAX_THEMES];
static int nthemes;

static char users[MAX_USERS][64];
static int nusers;

static Theme cur_theme = {
	.name = "default",
	.bg = "#192039",
	.fg = "#d8d5df",
	.border = "#393444",
	.accent = "#9badff",
	.on_accent = "#11182e",
	.st_bg = "#151b30",
	.st_fg = "#e4e0e9",
	.error = "#f38ba8",
};

#define MAX_MENU_ITEMS     64
#define MAX_VISIBLE_LINES  8
#define TEXTW(X)           (drw_fontset_getwidth(drw, (X)) + lrpad)

typedef enum { MODE_MAIN, MODE_PASSWORD, MODE_USER, MODE_THEME, MODE_CUSTOM_CMD } Mode;
typedef enum {
	ACT_SESSION,
	ACT_CUSTOM_CMD,
	ACT_USER,
	ACT_THEME,
	ACT_REBOOT,
	ACT_POWEROFF,
	ACT_PICK_USER,
	ACT_PICK_THEME
} Action;

typedef struct {
	char label[192];
	Action act;
	int index;
} MenuItem;

enum {
	SchemeNorm,
	SchemeSel,
	SchemePrompt,
	SchemeBox,
	SchemeBorder,
	SchemeErrBar,
	SchemeLast
};

static char cur_user[64];
static char last_session_id[128];
static char last_theme_name[128];
static char custom_cmd[512];
static char input_buf[512];
static char pass_buf[256];
static char status_msg[256];
static int status_is_err = 0;

static Mode mode = MODE_MAIN;
static const Session *pending_sess = NULL;
static int pending_is_custom = 0;

static MenuItem all_items[MAX_MENU_ITEMS];
static int nall_items = 0;
static MenuItem vis_items[MAX_MENU_ITEMS];
static int nvis_items = 0;
static int sel_idx = 0;
static int scroll_off = 0;

static int preview_mode = 0;
static const char *backgrounds_override = NULL;

static Display *dpy = NULL;
static int screen;
static Window root, bar_win, menu_win;
static Drw *drw = NULL;
static Clr *scheme[SchemeLast];
static int sw, sh, bh, lrpad, last_menu_h = -1;
static int xkb_event_base = -1;
static XIM xim = NULL;
static XIC xic = NULL;

static void refresh_schemes(void);
static void draw_bar(void);
static void draw_menu(void);

static pid_t
spawn_bg(char *const argv[])
{
	pid_t pid = fork();

	if (pid < 0)
		return -1;
	if (pid == 0) {
		int devnull = open("/dev/null", O_RDWR);
		if (devnull >= 0) {
			dup2(devnull, STDIN_FILENO);
			dup2(devnull, STDOUT_FILENO);
			dup2(devnull, STDERR_FILENO);
			if (devnull > STDERR_FILENO)
				close(devnull);
		}
		execvp(argv[0], argv);
		_exit(127);
	}
	return pid;
}

static int
run_wait(char *const argv[])
{
	pid_t pid = spawn_bg(argv);
	int status = 0;

	if (pid < 0)
		return -1;
	if (waitpid(pid, &status, 0) < 0)
		return -1;
	return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

static int
is_hex_color(const char *s)
{
	return s && s[0] == '#' && strlen(s) == 7 &&
		strspn(s + 1, "0123456789abcdefABCDEF") == 6;
}

static void
parse_theme_tokens(const char *line, Theme *t)
{
	const char *p = line;

	while (*p) {
		char key[32], val[32];
		size_t klen = 0, vlen = 0;

		while (*p && isspace((unsigned char)*p))
			p++;
		if (!*p || *p == '#')
			break;
		while (*p && *p != '=' && !isspace((unsigned char)*p) && klen + 1 < sizeof key)
			key[klen++] = *p++;
		key[klen] = '\0';
		if (*p != '=') {
			while (*p && !isspace((unsigned char)*p))
				p++;
			continue;
		}
		p++;
		if (*p == '\'' || *p == '"') {
			char q = *p++;
			while (*p && *p != q && vlen + 1 < sizeof val)
				val[vlen++] = *p++;
			if (*p == q)
				p++;
		} else {
			while (*p && !isspace((unsigned char)*p) && vlen + 1 < sizeof val)
				val[vlen++] = *p++;
		}
		val[vlen] = '\0';
		if (!is_hex_color(val))
			continue;
		if (strcmp(key, "DWM_BG") == 0)
			copy_trunc(t->bg, sizeof t->bg, val);
		else if (strcmp(key, "DWM_FG") == 0)
			copy_trunc(t->fg, sizeof t->fg, val);
		else if (strcmp(key, "DWM_BORDER") == 0)
			copy_trunc(t->border, sizeof t->border, val);
		else if (strcmp(key, "DWM_ACCENT") == 0)
			copy_trunc(t->accent, sizeof t->accent, val);
		else if (strcmp(key, "DWM_ON_ACCENT") == 0)
			copy_trunc(t->on_accent, sizeof t->on_accent, val);
		else if (strcmp(key, "DWM_ST_BG") == 0)
			copy_trunc(t->st_bg, sizeof t->st_bg, val);
		else if (strcmp(key, "DWM_ST_FG") == 0)
			copy_trunc(t->st_fg, sizeof t->st_fg, val);
		else if (strcmp(key, "GREETER_ERROR") == 0)
			copy_trunc(t->error, sizeof t->error, val);
	}
}

static void
load_theme_file(const char *path, Theme *t)
{
	FILE *f = fopen(path, "r");
	char buf[512];

	if (!f)
		return;
	while (fgets(buf, sizeof buf, f))
		parse_theme_tokens(buf, t);
	fclose(f);
}

static void
scan_themes(const char *dir)
{
	DIR *d;
	struct dirent *de;

	if (!dir || !(d = opendir(dir)))
		return;
	while ((de = readdir(d)) != NULL && nthemes < MAX_THEMES) {
		size_t len = strlen(de->d_name);
		char tpath[512], ppath[512];
		Theme t;

		if (len <= 6 || strcmp(de->d_name + len - 6, ".theme") != 0)
			continue;
		t = cur_theme;
		copy_trunc(t.name, sizeof t.name, de->d_name);
		if (len > 6)
			t.name[len - 6 < sizeof t.name ? len - 6 : sizeof t.name - 1] = '\0';
		snprintf(tpath, sizeof tpath, "%.255s/%.250s", dir, de->d_name);
		snprintf(ppath, sizeof ppath, "%.255s/%.250s.png", dir, t.name);
		if (access(tpath, R_OK) != 0 || access(ppath, R_OK) != 0)
			continue;
		snprintf(t.png, sizeof t.png, "%s", ppath);
		load_theme_file(tpath, &t);
		themes[nthemes++] = t;
	}
	closedir(d);
}

static void
apply_theme(const Theme *t)
{
	cur_theme = *t;
	copy_trunc(last_theme_name, sizeof last_theme_name, cur_theme.name);

	if (!preview_mode && cur_theme.png[0]) {
		char *feh_argv[] = { "feh", "--no-fehbg", "--bg-fill", cur_theme.png, NULL };
		run_wait(feh_argv);
	}
	if (drw) {
		refresh_schemes();
		draw_bar();
		draw_menu();
	}
}

static void
utf8_pop(char *s)
{
	size_t n = strlen(s);

	if (n == 0)
		return;
	n--;
	while (n > 0 && ((unsigned char)s[n] & 0xc0) == 0x80)
		n--;
	s[n] = '\0';
}

static const char *
visible_tail(const char *s, int max_w)
{
	const char *p = s;

	if (!s || max_w <= 0)
		return "";
	while (*p && (int)drw_fontset_getwidth(drw, p) > max_w) {
		p++;
		while (*p && ((unsigned char)*p & 0xc0) == 0x80)
			p++;
	}
	return p;
}

static int
read_battery(char *out, size_t cap)
{
	/* empty, 10% to 90% in steps of ten, full */
	static const char *levels[] = {
		"\xf3\xb0\x82\x8e", "\xf3\xb0\x81\xba", "\xf3\xb0\x81\xbb", "\xf3\xb0\x81\xbc",
		"\xf3\xb0\x81\xbd", "\xf3\xb0\x81\xbe", "\xf3\xb0\x81\xbf", "\xf3\xb0\x82\x80",
		"\xf3\xb0\x82\x81", "\xf3\xb0\x82\x82", "\xf3\xb0\x81\xb9"
	};
	FILE *f;
	int pct = -1, level;
	char st[32] = "";
	const char *icon;

	f = fopen("/sys/class/power_supply/BAT0/capacity", "r");
	if (!f)
		return 0;
	if (fscanf(f, "%d", &pct) != 1) {
		fclose(f);
		return 0;
	}
	fclose(f);

	f = fopen("/sys/class/power_supply/BAT0/status", "r");
	if (f) {
		if (fgets(st, sizeof st, f))
			strip_newline(st);
		fclose(f);
	}

	level = pct < 0 ? 0 : pct > 100 ? 10 : pct / 10;
	if (strcmp(st, "Charging") == 0)
		icon = "\xf3\xb0\x82\x84";
	else
		icon = levels[level];

	snprintf(out, cap, "%s %d%% \xe2\x80\xa2 ", icon, pct);
	return 1;
}

static void
read_layout(char *out, size_t cap)
{
	XkbStateRec state;

	memset(&state, 0, sizeof state);
	if (XkbGetState(dpy, XkbUseCoreKbd, &state) == Success && state.group == 1)
		snprintf(out, cap, "\xef\x84\x9c ua \xe2\x80\xa2 ");
	else
		snprintf(out, cap, "\xef\x84\x9c us \xe2\x80\xa2 ");
}

static void
refresh_schemes(void)
{
	const char *norm[]   = { cur_theme.fg,        cur_theme.bg,     cur_theme.border };
	const char *sel[]    = { cur_theme.on_accent, cur_theme.accent, cur_theme.accent };
	const char *prompt[] = { cur_theme.accent,    cur_theme.st_bg,  cur_theme.border };
	const char *box[]    = { cur_theme.st_fg,     cur_theme.st_bg,  cur_theme.border };
	const char *border[] = { cur_theme.border,    cur_theme.bg,     cur_theme.border };
	const char *errbar[] = { cur_theme.error,     cur_theme.st_bg,  cur_theme.border };
	const char **cols[SchemeLast] = { norm, sel, prompt, box, border, errbar };
	int i;

	for (i = 0; i < SchemeLast; i++) {
		if (scheme[i])
			drw_scm_free(drw, scheme[i], 3);
		scheme[i] = drw_scm_create(drw, cols[i], 3);
	}
	if (bar_win)
		XSetWindowBackground(dpy, bar_win, scheme[SchemeNorm][ColBg].pixel);
	if (menu_win)
		XSetWindowBackground(dpy, menu_win, scheme[SchemeNorm][ColBg].pixel);
}

static void
draw_bar(void)
{
	char host[64] = "localhost";
	char host_s[80], bat_s[32] = "", kbd_s[32], date_s[64];
	time_t now;
	struct tm *tm;
	const char *blocks[3];
	int lw, rx, w, i;

	if (!drw || !bar_win)
		return;

	gethostname(host, sizeof host);
	host[sizeof host - 1] = '\0';

	drw_setscheme(drw, scheme[SchemeNorm]);
	drw_rect(drw, 0, 0, (unsigned int)sw, (unsigned int)bh, 1, 1);

	snprintf(host_s, sizeof host_s, "\xef\x80\xa3 %.60s", host);
	lw = (int)TEXTW(host_s);
	drw_setscheme(drw, scheme[SchemeSel]);
	drw_text(drw, 0, 0, (unsigned int)lw, (unsigned int)bh, (unsigned int)(lrpad / 2), host_s, 0);

	now = time(NULL);
	tm = localtime(&now);
	if (tm)
		strftime(date_s, sizeof date_s,
			"\xf3\xb0\x83\xae %a, %b %e \xe2\x80\xa2 \xf3\xb0\xa5\x94 %H:%M ", tm);
	else
		copy_trunc(date_s, sizeof date_s,
			"\xf3\xb0\x83\xae --- \xe2\x80\xa2 \xf3\xb0\xa5\x94 --:-- ");
	read_layout(kbd_s, sizeof kbd_s);
	read_battery(bat_s, sizeof bat_s);

	/* blocks end in a bullet, like the slstatus text in the dwm bar */
	blocks[0] = date_s;
	blocks[1] = kbd_s;
	blocks[2] = bat_s;
	rx = sw - 2; /* 2px right padding, as in dwm */
	drw_setscheme(drw, scheme[SchemeNorm]);
	for (i = 0; i < 3; i++) {
		if (!blocks[i][0])
			continue;
		w = (int)drw_fontset_getwidth(drw, blocks[i]);
		if (rx - w < lw)
			continue;
		rx -= w;
		drw_text(drw, rx, 0, (unsigned int)w, (unsigned int)bh, 0, blocks[i], 0);
	}

	drw_map(drw, bar_win, 0, 0, (unsigned int)sw, (unsigned int)bh);
}

static const char *
cistrstr(const char *s, const char *sub)
{
	size_t len;

	if (!sub || !*sub)
		return s;
	len = strlen(sub);
	for (; *s; s++) {
		if (strncasecmp(s, sub, len) == 0)
			return s;
	}
	return NULL;
}

static void
add_item(const char *label, Action act, int index)
{
	if (nall_items >= MAX_MENU_ITEMS)
		return;
	copy_trunc(all_items[nall_items].label, sizeof all_items[nall_items].label, label);
	all_items[nall_items].act = act;
	all_items[nall_items].index = index;
	nall_items++;
}

static void
clamp_scroll(void)
{
	if (nvis_items <= 0) {
		sel_idx = 0;
		scroll_off = 0;
		return;
	}
	if (sel_idx < 0)
		sel_idx = 0;
	if (sel_idx >= nvis_items)
		sel_idx = nvis_items - 1;
	if (sel_idx < scroll_off)
		scroll_off = sel_idx;
	else if (sel_idx >= scroll_off + MAX_VISIBLE_LINES)
		scroll_off = sel_idx - MAX_VISIBLE_LINES + 1;
}

static void
filter_items(void)
{
	int i;

	nvis_items = 0;
	for (i = 0; i < nall_items; i++) {
		if (!input_buf[0] || cistrstr(all_items[i].label, input_buf) != NULL)
			vis_items[nvis_items++] = all_items[i];
	}
	sel_idx = 0;
	scroll_off = 0;
	clamp_scroll();
}

static void
build_items(void)
{
	char line[192];
	int i;

	nall_items = 0;
	if (mode == MODE_MAIN) {
		for (i = 0; i < nsessions; i++) {
			if (last_session_id[0] && strcmp(sessions[i].id, last_session_id) == 0) {
				snprintf(line, sizeof line, "[%s] %.160s",
					sessions[i].type == SESS_X11 ? "X11" : "Wayland", sessions[i].name);
				add_item(line, ACT_SESSION, i);
			}
		}
		for (i = 0; i < nsessions; i++) {
			if (last_session_id[0] && strcmp(sessions[i].id, last_session_id) == 0)
				continue;
			snprintf(line, sizeof line, "[%s] %.160s",
				sessions[i].type == SESS_X11 ? "X11" : "Wayland", sessions[i].name);
			add_item(line, ACT_SESSION, i);
		}
		add_item("Custom command...", ACT_CUSTOM_CMD, 0);
		snprintf(line, sizeof line, "User: %.63s", cur_user);
		add_item(line, ACT_USER, 0);
		if (nthemes > 0) {
			snprintf(line, sizeof line, "Theme: %.127s", cur_theme.name);
			add_item(line, ACT_THEME, 0);
		}
		add_item("Reboot", ACT_REBOOT, 0);
		add_item("Poweroff", ACT_POWEROFF, 0);
	} else if (mode == MODE_USER) {
		for (i = 0; i < nusers; i++)
			add_item(users[i], ACT_PICK_USER, i);
	} else if (mode == MODE_THEME) {
		for (i = 0; i < nthemes; i++)
			add_item(themes[i].name, ACT_PICK_THEME, i);
	}
	filter_items();
}

static void
draw_menu(void)
{
	char prompt[96];
	int nvis, menu_h, pw, sw_msg = 0, avail_w, i;

	if (!drw || !menu_win)
		return;

	nvis = (mode == MODE_PASSWORD || mode == MODE_CUSTOM_CMD)
		? 0
		: MIN(nvis_items, MAX_VISIBLE_LINES);
	menu_h = 1 + bh + (nvis > 0 ? 1 + nvis * bh : 0);

	if (menu_h != last_menu_h) {
		XMoveResizeWindow(dpy, menu_win, 0, sh - menu_h, (unsigned int)sw, (unsigned int)menu_h);
		last_menu_h = menu_h;
	}

	drw_setscheme(drw, scheme[SchemeBorder]);
	drw_rect(drw, 0, 0, (unsigned int)sw, 1, 1, 0);

	drw_setscheme(drw, scheme[SchemeBox]);
	drw_rect(drw, 0, 1, (unsigned int)sw, (unsigned int)bh, 1, 1);

	if (mode == MODE_PASSWORD)
		copy_trunc(prompt, sizeof prompt, "password:");
	else if (mode == MODE_USER)
		copy_trunc(prompt, sizeof prompt, "user:");
	else if (mode == MODE_THEME)
		copy_trunc(prompt, sizeof prompt, "theme:");
	else if (mode == MODE_CUSTOM_CMD)
		copy_trunc(prompt, sizeof prompt, "cmd:");
	else
		snprintf(prompt, sizeof prompt, "%.63s:", cur_user);

	pw = (int)TEXTW(prompt);
	if (pw > sw / 2)
		pw = sw / 2;
	drw_setscheme(drw, scheme[SchemePrompt]);
	drw_text(drw, 0, 1, (unsigned int)pw, (unsigned int)bh, (unsigned int)(lrpad / 2), prompt, 0);

	if (status_msg[0]) {
		sw_msg = (int)TEXTW(status_msg);
		if (sw_msg > sw - pw - 20)
			sw_msg = sw - pw - 20;
		if (sw_msg > 0) {
			drw_setscheme(drw, scheme[status_is_err ? SchemeErrBar : SchemePrompt]);
			drw_text(drw, sw - sw_msg, 1, (unsigned int)sw_msg, (unsigned int)bh,
				(unsigned int)(lrpad / 2), status_msg, 0);
		} else {
			sw_msg = 0;
		}
	}

	avail_w = (sw - sw_msg) - pw - 8;
	if (mode == MODE_PASSWORD) {
		if (avail_w > 4) {
			drw_setscheme(drw, scheme[SchemePrompt]);
			drw_rect(drw, pw + 4, 5, 2, (unsigned int)(bh - 8), 1, 0);
		}
	} else if (avail_w > 0) {
		const char *vis = visible_tail(input_buf, avail_w);
		int cx;
		if (vis[0]) {
			drw_setscheme(drw, scheme[SchemeBox]);
			drw_text(drw, pw, 1, (unsigned int)(avail_w + 8), (unsigned int)bh, 4, vis, 0);
		}
		cx = pw + 4 + (int)drw_fontset_getwidth(drw, vis) + 1;
		if (cx < sw - sw_msg - 4) {
			drw_setscheme(drw, scheme[SchemePrompt]);
			drw_rect(drw, cx, 5, 2, (unsigned int)(bh - 8), 1, 0);
		}
	}

	if (nvis > 0) {
		drw_setscheme(drw, scheme[SchemeBorder]);
		drw_rect(drw, 0, 1 + bh, (unsigned int)sw, 1, 1, 0);
		for (i = 0; i < nvis; i++) {
			int idx = scroll_off + i;
			int iy = 1 + bh + 1 + i * bh;
			drw_setscheme(drw, scheme[idx == sel_idx ? SchemeSel : SchemeNorm]);
			drw_text(drw, 0, iy, (unsigned int)sw, (unsigned int)bh,
				(unsigned int)(lrpad / 2), vis_items[idx].label, 0);
		}
	}

	drw_map(drw, menu_win, 0, 0, (unsigned int)sw, (unsigned int)menu_h);
}

static void
scan_users(void)
{
	struct passwd *pw;

	setpwent();
	while ((pw = getpwent()) != NULL && nusers < MAX_USERS) {
		size_t slen;
		if (pw->pw_uid < 1000 || pw->pw_uid >= 65534)
			continue;
		if (!pw->pw_shell)
			continue;
		slen = strlen(pw->pw_shell);
		if ((slen >= 7 && strcmp(pw->pw_shell + slen - 7, "nologin") == 0) ||
		    (slen >= 5 && strcmp(pw->pw_shell + slen - 5, "false") == 0))
			continue;
		snprintf(users[nusers++], sizeof users[0], "%s", pw->pw_name);
	}
	endpwent();
	if (nusers > 0)
		snprintf(cur_user, sizeof cur_user, "%s", users[0]);
	else
		snprintf(cur_user, sizeof cur_user, "serhii");
}

static const char *
state_path(void)
{
	return preview_mode ? STATE_PREVIEW : STATE_SYS;
}

static void
load_state(void)
{
	FILE *f = fopen(state_path(), "r");
	char line[256];

	if (!f)
		return;
	while (fgets(line, sizeof line, f)) {
		strip_newline(line);
		if (strncmp(line, "user=", 5) == 0 && line[5])
			copy_trunc(cur_user, sizeof cur_user, line + 5);
		else if (strncmp(line, "session=", 8) == 0 && line[8])
			copy_trunc(last_session_id, sizeof last_session_id, line + 8);
		else if (strncmp(line, "theme=", 6) == 0 && line[6])
			copy_trunc(last_theme_name, sizeof last_theme_name, line + 6);
	}
	fclose(f);
}

static void
save_state(const char *session_id)
{
	FILE *f = fopen(state_path(), "w");

	if (!f)
		return;
	fprintf(f, "user=%s\nsession=%s\ntheme=%s\n",
		cur_user, session_id ? session_id : last_session_id, cur_theme.name);
	fclose(f);
}

static void
show_auth_message(const char *msg)
{
	snprintf(status_msg, sizeof status_msg, "%.255s", msg);
	status_is_err = 0;
	draw_menu();
	XFlush(dpy);
}

static int
authenticate_and_start(const Session *sess, const char *custom, const char *password)
{
	SessionCommand cmd;

	if (session_command(sess, custom, &cmd) < 0) {
		snprintf(status_msg, sizeof status_msg, "invalid session command");
		status_is_err = 1;
		return -1;
	}

	if (preview_mode) {
		char req[4096];

		if (greetd_start_request(cmd.argv, cmd.env, req, sizeof req) == 0) {
			printf("%s\n", req);
			fflush(stdout);
		}
		return 1;
	}

	if (greetd_login(cur_user, password, cmd.argv, cmd.env,
	                 show_auth_message, status_msg, sizeof status_msg) < 0) {
		status_is_err = 1;
		return -1;
	}

	if (sess->type != SESS_CUSTOM)
		save_state(sess->id);
	return 1;
}

static void
ui_init(void)
{
	static const char *fonts[] = {
		"JetBrains Mono:size=10",
		"Symbols Nerd Font:size=10",
		"monospace:size=10",
	};
	XSetWindowAttributes swa;
	int i, fh, max_menu_h, init_menu_h, init_nvis;
	struct timespec ts = { .tv_sec = 0, .tv_nsec = 10000000L };

	setlocale(LC_CTYPE, "");
	XSetLocaleModifiers("");

	if (!(dpy = XOpenDisplay(NULL)))
		die("dwm-greeter: cannot open display");
	screen = DefaultScreen(dpy);
	root = RootWindow(dpy, screen);
	sw = DisplayWidth(dpy, screen);
	sh = DisplayHeight(dpy, screen);

	if (XkbQueryExtension(dpy, NULL, &xkb_event_base, NULL, NULL, NULL))
		XkbSelectEvents(dpy, XkbUseCoreKbd, XkbStateNotifyMask, XkbStateNotifyMask);

	drw = drw_create(dpy, screen, root, (unsigned int)sw, 64);
	if (!drw_fontset_create(drw, fonts, LENGTH(fonts)))
		die("dwm-greeter: no fonts could be loaded");

	fh = drw->fonts->h;
	lrpad = fh;
	bh = fh + 8;
	max_menu_h = 1 + bh + 1 + MAX_VISIBLE_LINES * bh;
	drw_resize(drw, (unsigned int)sw, (unsigned int)(max_menu_h > bh ? max_menu_h : bh));

	refresh_schemes();

	swa.override_redirect = True;
	swa.background_pixel = scheme[SchemeNorm][ColBg].pixel;
	swa.event_mask = ExposureMask;
	bar_win = XCreateWindow(dpy, root, 0, 0, (unsigned int)sw, (unsigned int)bh, 0,
		CopyFromParent, CopyFromParent, CopyFromParent,
		CWOverrideRedirect | CWBackPixel | CWEventMask, &swa);

	build_items();
	init_nvis = MIN(nvis_items, MAX_VISIBLE_LINES);
	init_menu_h = 1 + bh + (init_nvis > 0 ? 1 + init_nvis * bh : 0);
	last_menu_h = init_menu_h;

	swa.event_mask = ExposureMask | KeyPressMask;
	menu_win = XCreateWindow(dpy, root, 0, sh - init_menu_h,
		(unsigned int)sw, (unsigned int)init_menu_h, 0,
		CopyFromParent, CopyFromParent, CopyFromParent,
		CWOverrideRedirect | CWBackPixel | CWEventMask, &swa);

	if ((xim = XOpenIM(dpy, NULL, NULL, NULL)) != NULL) {
		xic = XCreateIC(xim, XNInputStyle, XIMPreeditNothing | XIMStatusNothing,
			XNClientWindow, menu_win, XNFocusWindow, menu_win, NULL);
	}

	XMapRaised(dpy, bar_win);
	XMapRaised(dpy, menu_win);
	XSetInputFocus(dpy, menu_win, RevertToPointerRoot, CurrentTime);
	for (i = 0; i < 100; i++) {
		if (XGrabKeyboard(dpy, menu_win, True, GrabModeAsync, GrabModeAsync,
		                  CurrentTime) == GrabSuccess)
			break;
		nanosleep(&ts, NULL);
	}
	draw_bar();
	draw_menu();
	XFlush(dpy);
}

static void
ui_cleanup(void)
{
	int i;

	if (!dpy)
		return;
	XUngrabKeyboard(dpy, CurrentTime);
	if (xic)
		XDestroyIC(xic);
	if (xim)
		XCloseIM(xim);
	if (menu_win)
		XDestroyWindow(dpy, menu_win);
	if (bar_win)
		XDestroyWindow(dpy, bar_win);
	for (i = 0; i < SchemeLast; i++) {
		if (scheme[i])
			drw_scm_free(drw, scheme[i], 3);
	}
	if (drw)
		drw_free(drw);
	XCloseDisplay(dpy);
	dpy = NULL;
}

static void
append_utf8(char *dst, size_t cap, const char *src, int len)
{
	size_t cur = strlen(dst);

	if (len <= 0 || cur + (size_t)len >= cap)
		return;
	memcpy(dst + cur, src, (size_t)len);
	dst[cur + (size_t)len] = '\0';
}

static void
enter_mode(Mode next_mode, const char *initial_input)
{
	mode = next_mode;
	if (initial_input)
		copy_trunc(input_buf, sizeof input_buf, initial_input);
	else
		input_buf[0] = '\0';
	explicit_bzero(pass_buf, sizeof pass_buf);
	status_msg[0] = '\0';
	status_is_err = 0;
	build_items();
	draw_menu();
}

static int
submit_password(void)
{
	copy_trunc(status_msg, sizeof status_msg, "Authenticating...");
	status_is_err = 0;
	draw_menu();
	XFlush(dpy);

	if (pending_is_custom) {
		Session cs;
		int rc;
		memset(&cs, 0, sizeof cs);
		cs.type = SESS_CUSTOM;
		copy_trunc(cs.id, sizeof cs.id, "custom");
		rc = authenticate_and_start(&cs, custom_cmd, pass_buf);
		explicit_bzero(pass_buf, sizeof pass_buf);
		if (rc == 1)
			return 1;
	} else if (pending_sess) {
		int rc = authenticate_and_start(pending_sess, NULL, pass_buf);
		explicit_bzero(pass_buf, sizeof pass_buf);
		if (rc == 1)
			return 1;
	} else {
		explicit_bzero(pass_buf, sizeof pass_buf);
		copy_trunc(status_msg, sizeof status_msg, "No session selected");
		status_is_err = 1;
	}
	draw_menu();
	return 0;
}

static int
handle_return(void)
{
	if (mode == MODE_PASSWORD)
		return submit_password();

	if (mode == MODE_CUSTOM_CMD) {
		if (!input_buf[0]) {
			copy_trunc(status_msg, sizeof status_msg, "Enter command");
			status_is_err = 1;
			draw_menu();
			return 0;
		}
		copy_trunc(custom_cmd, sizeof custom_cmd, input_buf);
		pending_sess = NULL;
		pending_is_custom = 1;
		enter_mode(MODE_PASSWORD, NULL);
		return 0;
	}

	if (mode == MODE_USER) {
		if (nvis_items > 0)
			copy_trunc(cur_user, sizeof cur_user, users[vis_items[sel_idx].index]);
		else if (input_buf[0])
			copy_trunc(cur_user, sizeof cur_user, input_buf);
		enter_mode(MODE_MAIN, NULL);
		return 0;
	}

	if (mode == MODE_THEME) {
		if (nvis_items > 0)
			apply_theme(&themes[vis_items[sel_idx].index]);
		enter_mode(MODE_MAIN, NULL);
		return 0;
	}

	if (nvis_items <= 0)
		return 0;

	switch (vis_items[sel_idx].act) {
	case ACT_SESSION:
		pending_sess = &sessions[vis_items[sel_idx].index];
		pending_is_custom = 0;
		enter_mode(MODE_PASSWORD, NULL);
		return 0;
	case ACT_CUSTOM_CMD:
		enter_mode(MODE_CUSTOM_CMD, custom_cmd);
		return 0;
	case ACT_USER:
		enter_mode(MODE_USER, NULL);
		return 0;
	case ACT_THEME:
		enter_mode(MODE_THEME, NULL);
		return 0;
	case ACT_REBOOT:
		if (preview_mode) {
			printf("[preview] systemctl reboot\n");
			fflush(stdout);
			return 1;
		}
		{
			char *rb[] = { "systemctl", "reboot", NULL };
			run_wait(rb);
		}
		return 0;
	case ACT_POWEROFF:
		if (preview_mode) {
			printf("[preview] systemctl poweroff\n");
			fflush(stdout);
			return 1;
		}
		{
			char *po[] = { "systemctl", "poweroff", NULL };
			run_wait(po);
		}
		return 0;
	default:
		return 0;
	}
}

static int
handle_key(XKeyEvent *ev)
{
	char buf[64];
	KeySym ksym = NoSymbol;
	Status st = 0;
	int len, is_list;

	if (xic)
		len = Xutf8LookupString(xic, ev, buf, (int)sizeof buf - 1, &ksym, &st);
	else
		len = XLookupString(ev, buf, (int)sizeof buf - 1, &ksym, NULL);
	if (len < 0)
		len = 0;
	buf[len] = '\0';

	is_list = (mode == MODE_MAIN || mode == MODE_USER || mode == MODE_THEME);

	if ((ev->state & ControlMask) && (ksym == XK_u || ksym == XK_U)) {
		if (mode == MODE_PASSWORD) {
			explicit_bzero(pass_buf, sizeof pass_buf);
		} else {
			input_buf[0] = '\0';
			if (is_list)
				filter_items();
		}
		status_msg[0] = '\0';
		draw_menu();
		return 0;
	}

	if (ksym == XK_Escape) {
		if (mode != MODE_MAIN) {
			enter_mode(MODE_MAIN, NULL);
			return 0;
		}
		if (input_buf[0]) {
			input_buf[0] = '\0';
			filter_items();
			status_msg[0] = '\0';
			draw_menu();
			return 0;
		}
		if (preview_mode)
			return 1;
		status_msg[0] = '\0';
		draw_menu();
		return 0;
	}

	if (is_list && nvis_items > 0) {
		if (ksym == XK_Down || ksym == XK_Tab ||
		    ((ev->state & ControlMask) && (ksym == XK_n || ksym == XK_N || ksym == XK_j || ksym == XK_J))) {
			sel_idx = (sel_idx + 1) % nvis_items;
			clamp_scroll();
			draw_menu();
			return 0;
		}
		if (ksym == XK_Up || ksym == XK_ISO_Left_Tab ||
		    (ksym == XK_Tab && (ev->state & ShiftMask)) ||
		    ((ev->state & ControlMask) && (ksym == XK_p || ksym == XK_P || ksym == XK_k || ksym == XK_K))) {
			sel_idx = (sel_idx + nvis_items - 1) % nvis_items;
			clamp_scroll();
			draw_menu();
			return 0;
		}
		if (ksym == XK_Home) {
			sel_idx = 0;
			clamp_scroll();
			draw_menu();
			return 0;
		}
		if (ksym == XK_End) {
			sel_idx = nvis_items - 1;
			clamp_scroll();
			draw_menu();
			return 0;
		}
		if (ksym == XK_Page_Up) {
			sel_idx -= MAX_VISIBLE_LINES;
			clamp_scroll();
			draw_menu();
			return 0;
		}
		if (ksym == XK_Page_Down) {
			sel_idx += MAX_VISIBLE_LINES;
			clamp_scroll();
			draw_menu();
			return 0;
		}
	}

	if (ksym == XK_Return || ksym == XK_KP_Enter)
		return handle_return();

	if (ksym == XK_BackSpace) {
		if (mode == MODE_PASSWORD) {
			utf8_pop(pass_buf);
		} else {
			utf8_pop(input_buf);
			if (is_list)
				filter_items();
		}
		status_msg[0] = '\0';
		draw_menu();
		return 0;
	}

	if (len > 0 && !(ev->state & (ControlMask | Mod1Mask)) && (unsigned char)buf[0] >= 0x20) {
		if (mode == MODE_PASSWORD) {
			append_utf8(pass_buf, sizeof pass_buf, buf, len);
		} else {
			append_utf8(input_buf, sizeof input_buf, buf, len);
			if (is_list)
				filter_items();
		}
		status_msg[0] = '\0';
		draw_menu();
	}
	return 0;
}

int
main(int argc, char **argv)
{
	int i, xfd, running = 1;
	const char *bg_dir = BACKGROUNDS_SYS;

	for (i = 1; i < argc; i++) {
		if (strcmp(argv[i], "--preview") == 0)
			preview_mode = 1;
		else if (strcmp(argv[i], "--backgrounds") == 0 && i + 1 < argc)
			backgrounds_override = argv[++i];
	}

	if (backgrounds_override) {
		bg_dir = backgrounds_override;
	} else if (preview_mode || access(BACKGROUNDS_SYS, R_OK | X_OK) != 0) {
		static char home_bg[512];
		const char *home = getenv("HOME");
		if (home) {
			snprintf(home_bg, sizeof home_bg, "%.480s/.local/share/backgrounds", home);
			if (access(home_bg, R_OK | X_OK) == 0)
				bg_dir = home_bg;
		}
	}

	scan_users();
	nsessions = session_scan(sessions, nsessions, MAX_SESSIONS,
		"/usr/share/xsessions", SESS_X11);
	nsessions = session_scan(sessions, nsessions, MAX_SESSIONS,
		"/usr/share/wayland-sessions", SESS_WAYLAND);
	scan_themes(bg_dir);
	load_state();

	if (nthemes > 0) {
		int tidx = 0;
		for (i = 0; i < nthemes; i++) {
			if (last_theme_name[0] && strcmp(themes[i].name, last_theme_name) == 0) {
				tidx = i;
				break;
			}
		}
		apply_theme(&themes[tidx]);
	}

	if (!preview_mode) {
		char *xkb[] = { "setxkbmap", "-layout", "us,ua", "-option", "grp:win_space_toggle", NULL };
		run_wait(xkb);
	}

	ui_init();
	xfd = ConnectionNumber(dpy);

	while (running) {
		struct pollfd pfd = { .fd = xfd, .events = POLLIN };
		XEvent ev;

		while (XPending(dpy)) {
			XNextEvent(dpy, &ev);
			if (ev.type == Expose && ev.xexpose.count == 0) {
				if (ev.xexpose.window == bar_win)
					draw_bar();
				else if (ev.xexpose.window == menu_win)
					draw_menu();
			} else if (ev.type == KeyPress) {
				if (handle_key(&ev.xkey)) {
					running = 0;
					break;
				}
			} else if (xkb_event_base >= 0 && ev.type == xkb_event_base) {
				draw_bar();
			}
		}
		if (!running)
			break;

		XFlush(dpy);
		if (poll(&pfd, 1, 1000) == 0)
			draw_bar();
	}

	explicit_bzero(pass_buf, sizeof pass_buf);
	ui_cleanup();
	return 0;
}
