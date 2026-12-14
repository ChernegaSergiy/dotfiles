/* See LICENSE file for copyright and license details. */
#include <locale.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <X11/XKBlib.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xft/Xft.h>

#include "drw.h"
#include "util.h"

#define TEXTW(X) (drw_fontset_getwidth(drw, (X)) + lrpad)

enum { SchemeNorm, SchemeSel };

static const char *fonts[] = {
	"JetBrainsMono Nerd Font Mono:size=10",
	"monospace:size=10",
};

static char col_bg[8]        = "#192039";
static char col_fg[8]        = "#d8d5df";
static char col_border[8]    = "#393444";
static char col_accent[8]    = "#9badff";
static char col_on_accent[8] = "#11182e";

static Display *dpy;
static int screen;
static int sw, sh, bh, lrpad;
static int xkb_event_base = -1;
static Window root, win;
static Drw *drw;
static Clr *scheme[2];
static Atom atom_palette, atom_msg;
static char hostname[64] = "linux";
static char msgtext[256];
static volatile sig_atomic_t running = 1;

static void
on_signal(int sig)
{
	(void)sig;
	running = 0;
}

static int
is_hex_color(const char *s)
{
	return s && s[0] == '#' && strlen(s) == 7 &&
		strspn(s + 1, "0123456789abcdefABCDEF") == 6;
}

static void
copy_hex_env(char *dst, const char *name)
{
	const char *v = getenv(name);

	if (is_hex_color(v))
		snprintf(dst, 8, "%s", v);
}

static int
gettextprop(Window w, Atom atom, char *text, unsigned int size)
{
	char **list = NULL;
	int n;
	XTextProperty name;

	if (!text || size == 0)
		return 0;
	text[0] = '\0';
	if (!XGetTextProperty(dpy, w, &name, atom) || !name.nitems)
		return 0;
	if (name.encoding == XA_STRING) {
		snprintf(text, size, "%s", (char *)name.value);
	} else if (XmbTextPropertyToTextList(dpy, &name, &list, &n) >= Success) {
		if (n > 0 && *list)
			snprintf(text, size, "%s", *list);
		XFreeStringList(list);
	}
	XFree(name.value);
	return 1;
}

static void
apply_schemes(void)
{
	const char *norm[3] = { col_fg, col_bg, col_border };
	const char *sel[3]  = { col_on_accent, col_accent, col_accent };

	if (scheme[SchemeNorm])
		drw_scm_free(drw, scheme[SchemeNorm], 3);
	if (scheme[SchemeSel])
		drw_scm_free(drw, scheme[SchemeSel], 3);
	scheme[SchemeNorm] = drw_scm_create(drw, norm, 3);
	scheme[SchemeSel]  = drw_scm_create(drw, sel, 3);
}

static void
reload_palette(void)
{
	char text[128], next[5][8];
	int off = 0, len, n;

	if (!gettextprop(root, atom_palette, text, sizeof text))
		return;
	for (n = 0; n < 5; n++, off += len) {
		if (sscanf(text + off, " %7s%n", next[n], &len) != 1)
			return;
		if (!is_hex_color(next[n]))
			return;
	}
	snprintf(col_bg, sizeof col_bg, "%s", next[0]);
	snprintf(col_fg, sizeof col_fg, "%s", next[1]);
	snprintf(col_border, sizeof col_border, "%s", next[2]);
	snprintf(col_accent, sizeof col_accent, "%s", next[3]);
	snprintf(col_on_accent, sizeof col_on_accent, "%s", next[4]);
	apply_schemes();
}

static int
read_battery(char *out, size_t cap)
{
	FILE *f;
	int pct = -1;
	char status[32] = "";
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
		if (fscanf(f, "%31s", status) != 1)
			status[0] = '\0';
		fclose(f);
	}

	if (strcmp(status, "Charging") == 0)
		icon = "\xef\x83\xa7"; /* U+F0E7 */
	else if (pct >= 75)
		icon = "\xef\x89\x80"; /* U+F240 */
	else if (pct >= 50)
		icon = "\xef\x89\x81"; /* U+F241 */
	else if (pct >= 25)
		icon = "\xef\x89\x82"; /* U+F242 */
	else if (pct >= 10)
		icon = "\xef\x89\x83"; /* U+F243 */
	else
		icon = "\xef\x89\x84"; /* U+F244 */

	snprintf(out, cap, "%s %d%%", icon, pct);
	return 1;
}

static const char *
read_layout(void)
{
	XkbStateRec state;

	if (XkbGetState(dpy, XkbUseCoreKbd, &state) == Success && state.group == 1)
		return "ua";
	return "us";
}

static void
build_status(char *out, size_t cap)
{
	char bat[32], tbuf[32];
	time_t now = time(NULL);
	struct tm *tm = localtime(&now);

	if (tm)
		strftime(tbuf, sizeof tbuf, "%d.%m  %H:%M", tm);
	else
		snprintf(tbuf, sizeof tbuf, "--.--  --:--");

	if (read_battery(bat, sizeof bat))
		snprintf(out, cap, "%s   \xef\x84\x9c %s   \xef\x80\x97 %s",
			bat, read_layout(), tbuf);
	else
		snprintf(out, cap, "\xef\x84\x9c %s   \xef\x80\x97 %s",
			read_layout(), tbuf);
}

static void
drawbar(void)
{
	char badge[96], status[128];
	int x, w, tw = 0;

	gettextprop(root, atom_msg, msgtext, sizeof msgtext);
	build_status(status, sizeof status);

	drw_setscheme(drw, scheme[SchemeNorm]);
	if (status[0]) {
		tw = TEXTW(status) - lrpad / 2;
		drw_text(drw, sw - tw, 0, tw, bh, 0, status, 0);
	}

	snprintf(badge, sizeof badge, "\xef\x80\xa3  %.63s", hostname);
	w = TEXTW(badge);
	drw_setscheme(drw, scheme[SchemeSel]);
	x = drw_text(drw, 0, 0, w, bh, lrpad / 2, badge, 0);

	if ((w = sw - tw - x) > 0) {
		drw_setscheme(drw, scheme[SchemeNorm]);
		if (msgtext[0])
			drw_text(drw, x, 0, w, bh, lrpad / 2, msgtext, 0);
		else
			drw_rect(drw, x, 0, w, bh, 1, 1);
	}

	drw_map(drw, win, 0, 0, sw, bh);
}

int
main(void)
{
	struct sigaction sa;
	XSetWindowAttributes wa;
	struct pollfd pfd;
	XEvent ev;

	setlocale(LC_CTYPE, "");
	if (gethostname(hostname, sizeof hostname) != 0)
		snprintf(hostname, sizeof hostname, "linux");
	hostname[sizeof hostname - 1] = '\0';

	memset(&sa, 0, sizeof sa);
	sa.sa_handler = on_signal;
	sigaction(SIGTERM, &sa, NULL);
	sigaction(SIGINT, &sa, NULL);

	if (!(dpy = XOpenDisplay(NULL)))
		die("dwm-greeter-bar: cannot open display");

	XkbQueryExtension(dpy, NULL, &xkb_event_base, NULL, NULL, NULL);
	XkbSelectEvents(dpy, XkbUseCoreKbd, XkbStateNotifyMask, XkbStateNotifyMask);

	screen = DefaultScreen(dpy);
	sw = DisplayWidth(dpy, screen);
	sh = DisplayHeight(dpy, screen);
	root = RootWindow(dpy, screen);

	copy_hex_env(col_bg, "DWM_BG");
	copy_hex_env(col_fg, "DWM_FG");
	copy_hex_env(col_border, "DWM_BORDER");
	copy_hex_env(col_accent, "DWM_ACCENT");
	copy_hex_env(col_on_accent, "DWM_ON_ACCENT");

	drw = drw_create(dpy, screen, root, sw, sh);
	if (!drw_fontset_create(drw, fonts, LENGTH(fonts)))
		die("dwm-greeter-bar: no fonts could be loaded");
	lrpad = drw->fonts->h;
	bh = drw->fonts->h + 8;

	atom_palette = XInternAtom(dpy, "_DWM_PALETTE", False);
	atom_msg = XInternAtom(dpy, "_DWM_GREETER_MSG", False);
	apply_schemes();
	reload_palette();

	wa.override_redirect = True;
	wa.background_pixmap = ParentRelative;
	wa.event_mask = ExposureMask;
	win = XCreateWindow(dpy, root, 0, 0, sw, bh, 0, DefaultDepth(dpy, screen),
		CopyFromParent, DefaultVisual(dpy, screen),
		CWOverrideRedirect | CWBackPixmap | CWEventMask, &wa);
	XSelectInput(dpy, root, PropertyChangeMask);
	XMapRaised(dpy, win);
	drawbar();
	XFlush(dpy);

	pfd.fd = ConnectionNumber(dpy);
	pfd.events = POLLIN;

	while (running) {
		int dirty = 0;

		while (XPending(dpy)) {
			XNextEvent(dpy, &ev);
			if (ev.type == Expose && ev.xexpose.count == 0) {
				dirty = 1;
			} else if (ev.type == PropertyNotify && ev.xproperty.window == root) {
				if (ev.xproperty.atom == atom_palette) {
					reload_palette();
					dirty = 1;
				} else if (ev.xproperty.atom == atom_msg) {
					dirty = 1;
				}
			} else if (xkb_event_base >= 0 && ev.type == xkb_event_base) {
				dirty = 1;
			}
		}
		if (dirty) {
			drawbar();
			XFlush(dpy);
		}
		if (!running)
			break;
		if (poll(&pfd, 1, 1000) == 0) {
			drawbar();
			XFlush(dpy);
		}
	}

	drw_scm_free(drw, scheme[SchemeNorm], 3);
	drw_scm_free(drw, scheme[SchemeSel], 3);
	drw_free(drw);
	XDestroyWindow(dpy, win);
	XCloseDisplay(dpy);
	return 0;
}
