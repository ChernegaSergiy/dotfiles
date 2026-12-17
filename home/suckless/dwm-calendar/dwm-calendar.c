/*
 * dwm-calendar - a month calendar that drops down from the dwm bar.
 *
 * Left/h and Right/l (or the scroll wheel) change the month, Up/k and Down/j
 * the year, Home/t returns to today. Escape, q or a click outside closes it.
 *
 * See LICENSE file for copyright and license details.
 */
#include <errno.h>
#include <limits.h>
#include <locale.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xft/Xft.h>
#include <X11/extensions/Xinerama.h>
#include <X11/keysym.h>

#include "drw.h"
#include "util.h"
#include "../theme.h"

/* the first colors of ThemeColors, in the same order */
enum { ColorBg = ThemeBg, ColorFg = ThemeFg, ColorBorder = ThemeBorder,
       ColorAccent = ThemeAccent, ColorOnAccent = ThemeOnAccent, ColorLast };
enum { SchemeNorm, SchemeToday, SchemeAccent, SchemeLast };

#include "config.h"

#define COLS 7
#define WEEKS 6
#define ROWS (2 + WEEKS) /* title, weekdays, weeks */

static Display *dpy;
static Window root, win;
static Drw *drw;
static Clr *scheme[SchemeLast];
static int screen;
static int cellw, rowh, pad, winw, winh;
static int year, month;          /* shown, month is 0..11 */
static struct tm today;
static ThemeColors theme;
static const char *colors[ColorLast];

/* Take the colors of the current theme file. */
static void
loadcolors(void)
{
	int i;

	theme_colors(&theme);
	for (i = 0; i < ColorLast; i++)
		colors[i] = theme.c[i];
}

static int
daysinmonth(int y, int m)
{
	static const int days[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };

	if (m == 1 && y % 4 == 0 && (y % 100 != 0 || y % 400 == 0))
		return 29;
	return days[m];
}

/* weekday of the first day of the month, 0 is Monday (Sakamoto's method) */
static int
firstweekday(int y, int m)
{
	static const int t[] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };

	if (m < 2)
		y--;
	return (y + y / 4 - y / 100 + y / 400 + t[m] + 1 + 6) % 7;
}

static void
cell(int x, int y, int w, const char *text, int s)
{
	int tw = drw_fontset_getwidth(drw, text);

	drw_setscheme(drw, scheme[s]);
	drw_text(drw, x, y, w, rowh, w > tw ? (w - tw) / 2 : 0, text, 0);
}

static void
draw(void)
{
	char buf[64];
	int i, d, pos, n, s;

	drw_setscheme(drw, scheme[SchemeNorm]);
	drw_rect(drw, 0, 0, winw, winh, 1, 1);

	cell(pad, pad, cellw, "‹", SchemeAccent);
	snprintf(buf, sizeof buf, "%s %d", months[month], year);
	cell(pad + cellw, pad, (COLS - 2) * cellw, buf, SchemeNorm);
	cell(pad + (COLS - 1) * cellw, pad, cellw, "›", SchemeAccent);

	for (i = 0; i < COLS; i++)
		cell(pad + i * cellw, pad + rowh, cellw, weekdays[i],
		     i >= 5 ? SchemeAccent : SchemeNorm);

	pos = firstweekday(year, month);
	n = daysinmonth(year, month);
	for (d = 1; d <= n; d++, pos++) {
		s = SchemeNorm;
		if (d == today.tm_mday && month == today.tm_mon
		    && year == today.tm_year + 1900)
			s = SchemeToday;
		snprintf(buf, sizeof buf, "%d", d);
		cell(pad + pos % COLS * cellw, pad + (2 + pos / COLS) * rowh,
		     cellw, buf, s);
	}
	drw_map(drw, win, 0, 0, winw, winh);
}

/* move by delta months, staying within the years 1..9999 */
static void
shift(int delta)
{
	int total = year * 12 + month + delta;

	if (total < 12 || total >= 10000 * 12)
		return;
	year = total / 12;
	month = total % 12;
	draw();
}

static void
showtoday(void)
{
	year = today.tm_year + 1900;
	month = today.tm_mon;
	draw();
}

/* The click or the key that started us may still hold a grab; retry. */
static void
grab(void)
{
	struct timespec ts = { .tv_sec = 0, .tv_nsec = 1000000 };
	int i, keyboard = 0, pointer = 0;

	for (i = 0; i < 1000; i++) {
		if (!keyboard)
			keyboard = XGrabKeyboard(dpy, root, True, GrabModeAsync,
				GrabModeAsync, CurrentTime) == GrabSuccess;
		if (!pointer)
			pointer = XGrabPointer(dpy, win, False, ButtonPressMask,
				GrabModeAsync, GrabModeAsync, None, None,
				CurrentTime) == GrabSuccess;
		if (keyboard && pointer)
			return;
		nanosleep(&ts, NULL);
	}
	die("dwm-calendar: cannot grab keyboard and pointer");
}

/* place the window below the bar, at the right edge of the pointer's monitor */
static void
position(int *x, int *y)
{
	XineramaScreenInfo *info;
	Window w;
	int i, n, px = 0, py = 0, di;
	unsigned int du;
	int mx = 0, my = 0, mw = DisplayWidth(dpy, screen);

	if ((info = XineramaQueryScreens(dpy, &n))) {
		XQueryPointer(dpy, root, &w, &w, &px, &py, &di, &di, &du);
		for (i = 0; i < n; i++)
			if (i == 0 || (px >= info[i].x_org && px < info[i].x_org + info[i].width
			    && py >= info[i].y_org && py < info[i].y_org + info[i].height)) {
				mx = info[i].x_org;
				my = info[i].y_org;
				mw = info[i].width;
			}
		XFree(info);
	}
	*x = mx + mw - winw - 2; /* 2: the window border */
	*y = my + drw->fonts->h + 8; /* the height of the dwm bar */
}

static void
setup(void)
{
	XSetWindowAttributes swa;
	XClassHint ch = { "dwm-calendar", "dwm-calendar" };
	Clr border;
	const char *names[2];
	int i, x, y;
	static const int pairs[SchemeLast][2] = { /* foreground, background */
		[SchemeNorm]   = { ColorFg,       ColorBg },
		[SchemeToday]  = { ColorOnAccent, ColorAccent },
		[SchemeAccent] = { ColorAccent,   ColorBg },
	};

	screen = DefaultScreen(dpy);
	root = RootWindow(dpy, screen);
	loadcolors();

	drw = drw_create(dpy, screen, root, 1, 1);
	if (!drw_fontset_create(drw, fonts, LENGTH(fonts)))
		die("dwm-calendar: no fonts could be loaded");
	for (i = 0; i < SchemeLast; i++) {
		names[ColFg] = colors[pairs[i][0]];
		names[ColBg] = colors[pairs[i][1]];
		scheme[i] = drw_scm_create(drw, names, 2);
	}
	drw_clr_create(drw, &border, colors[ColorBorder]);

	cellw = drw->fonts->h * 2;
	rowh = drw->fonts->h + 8;
	pad = drw->fonts->h / 2;
	winw = COLS * cellw + 2 * pad;
	winh = ROWS * rowh + 2 * pad;
	drw_resize(drw, winw, winh);

	position(&x, &y);
	swa.override_redirect = True;
	swa.background_pixel = scheme[SchemeNorm][ColBg].pixel;
	swa.border_pixel = border.pixel;
	swa.event_mask = ExposureMask | KeyPressMask | VisibilityChangeMask;
	win = XCreateWindow(dpy, root, x, y, winw, winh, 1,
		CopyFromParent, CopyFromParent, CopyFromParent,
		CWOverrideRedirect | CWBackPixel | CWBorderPixel | CWEventMask, &swa);
	XSetClassHint(dpy, win, &ch);
	XMapRaised(dpy, win);
	grab();
}

/* Refresh today before handling input, even if the clock changed while idle.
 * Return the poll timeout in milliseconds, retrying clock errors in a minute. */
static int
refreshdate(void)
{
	struct tm local, next;
	time_t now = time(NULL), midnight;
	double seconds;

	if (now == (time_t)-1 || !localtime_r(&now, &local))
		return 60000;
	if (local.tm_year != today.tm_year || local.tm_yday != today.tm_yday) {
		if (year == today.tm_year + 1900 && month == today.tm_mon) {
			year = local.tm_year + 1900;
			month = local.tm_mon;
		}
		today = local;
		draw();
	}
	next = local;
	next.tm_mday++;
	next.tm_hour = next.tm_min = next.tm_sec = 0;
	next.tm_isdst = -1;
	midnight = mktime(&next);
	if (midnight == (time_t)-1)
		return 60000;
	seconds = difftime(midnight, now);
	if (seconds <= 0 || seconds > INT_MAX / 1000)
		return 60000;
	return (int)seconds * 1000;
}

static void
run(void)
{
	struct pollfd fd = { .fd = ConnectionNumber(dpy), .events = POLLIN };
	XEvent ev;
	int x, y, timeout;

	for (;;) {
		timeout = refreshdate();
		if (!XPending(dpy)) {
			if (poll(&fd, 1, timeout) < 0) {
				if (errno == EINTR)
					continue;
				die("dwm-calendar: poll:");
			}
			if (fd.revents & (POLLERR | POLLHUP | POLLNVAL))
				return;
			continue;
		}
		XNextEvent(dpy, &ev);
		switch (ev.type) {
		case Expose:
			if (ev.xexpose.count == 0)
				draw();
			break;
		case VisibilityNotify:
			if (ev.xvisibility.state != VisibilityUnobscured)
				XRaiseWindow(dpy, win);
			break;
		case KeyPress:
			switch (XLookupKeysym(&ev.xkey, 0)) {
			case XK_Escape: case XK_q: return;
			case XK_Left:   case XK_h: shift(-1); break;
			case XK_Right:  case XK_l: shift(1); break;
			case XK_Up:     case XK_k: shift(-12); break;
			case XK_Down:   case XK_j: shift(12); break;
			case XK_Home:   case XK_t: showtoday(); break;
			}
			break;
		case ButtonPress:
			x = ev.xbutton.x;
			y = ev.xbutton.y;
			if (ev.xbutton.button == Button4) {
				shift(-1);
			} else if (ev.xbutton.button == Button5) {
				shift(1);
			} else if (x < 0 || y < 0 || x >= winw || y >= winh) {
				return;
			} else if (ev.xbutton.button == Button1
			           && y >= pad && y < pad + rowh) {
				/* title row: arrows change the month, the name returns */
				if (x < pad + cellw)
					shift(-1);
				else if (x >= pad + (COLS - 1) * cellw)
					shift(1);
				else
					showtoday();
			}
			break;
		}
	}
}

int
main(void)
{
	time_t now;
	int i;

	if (!setlocale(LC_CTYPE, ""))
		fputs("dwm-calendar: no locale support\n", stderr);
	if (!(dpy = XOpenDisplay(NULL)))
		die("dwm-calendar: cannot open display");

	now = time(NULL);
	if (now == (time_t)-1 || !localtime_r(&now, &today))
		die("dwm-calendar: cannot determine the local date");
	year = today.tm_year + 1900;
	month = today.tm_mon;

	setup();
	run();

	XUngrabPointer(dpy, CurrentTime);
	XUngrabKeyboard(dpy, CurrentTime);
	for (i = 0; i < SchemeLast; i++)
		free(scheme[i]);
	drw_free(drw);
	XCloseDisplay(dpy);
	return 0;
}
