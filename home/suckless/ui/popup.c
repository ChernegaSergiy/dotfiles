/* See LICENSE file for copyright and license details. */
#include <string.h>
#include <time.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/Xinerama.h>
#include <X11/Xft/Xft.h>
#include "drw.h"
#include "metrics.h"
#include "../theme.h"
#include "popup.h"
#include "util.h"

typedef struct { int x, y, w, h; } MonitorRect;

static MonitorRect
popup_monitor(Display *dpy, const Point *point)
{
	int screen = DefaultScreen(dpy), n = 0, x = 0, y = 0, dx, dy;
	MonitorRect r = { 0, 0, DisplayWidth(dpy, screen), DisplayHeight(dpy, screen) };
	XineramaScreenInfo *info = XineramaQueryScreens(dpy, &n);
	Window root, child;
	unsigned int mask;

	if (info) {
		if (point) {
			x = point->x;
			y = point->y;
		} else
			XQueryPointer(dpy, DefaultRootWindow(dpy), &root, &child,
			              &x, &y, &dx, &dy, &mask);
		for (int i = 0; i < n; i++) {
			MonitorRect m = { info[i].x_org, info[i].y_org, info[i].width, info[i].height };
			if (!i)
				r = m;
			if (x >= m.x && x < m.x + m.w && y >= m.y && y < m.y + m.h) {
				r = m;
				break;
			}
		}
		XFree(info);
	}
	return r;
}

static Window
openwindow(Display *dpy, char *name, int x, int y, int w, int h,
           unsigned long bg, unsigned long border, unsigned int buttons)
{
	XSetWindowAttributes a = {
		.override_redirect = True, .background_pixel = bg, .border_pixel = border,
		.event_mask = ExposureMask | KeyPressMask | VisibilityChangeMask,
	};
	XClassHint hint = { name, name };
	Window win = XCreateWindow(dpy, DefaultRootWindow(dpy), x, y, w, h, UI_BORDER,
		CopyFromParent, CopyFromParent, CopyFromParent,
		CWOverrideRedirect | CWBackPixel | CWBorderPixel | CWEventMask, &a);
	struct timespec delay = { .tv_nsec = 1000000 };
	int keyboard = 0, pointer = 0;

	XSetClassHint(dpy, win, &hint);
	XStoreName(dpy, win, name);
	XMapRaised(dpy, win);
	if (!buttons)
		return win;
	/* The launching shortcut or mouse button may still hold a grab. */
	for (int i = 0; i < 1000; i++) {
		if (!keyboard)
			keyboard = XGrabKeyboard(dpy, win, False, GrabModeAsync,
				GrabModeAsync, CurrentTime) == GrabSuccess;
		if (!pointer)
			pointer = XGrabPointer(dpy, win, False, buttons, GrabModeAsync,
				GrabModeAsync, None, None, CurrentTime) == GrabSuccess;
		if (keyboard && pointer)
			return win;
		nanosleep(&delay, NULL);
	}
	die("%s: cannot grab keyboard and pointer", name);
	return None;
}

/* dwm creates one full-width override-redirect bar per monitor. A hidden
 * bar is moved off screen, so only count a bar at this monitor's top. */
static int
topbarheight(Display *dpy, MonitorRect m)
{
	Window root, parent, *windows;
	unsigned int n;
	int height = 0;

	if (!XQueryTree(dpy, DefaultRootWindow(dpy), &root, &parent, &windows, &n))
		return 0;
	for (unsigned int i = 0; i < n; i++) {
		XWindowAttributes a;
		XClassHint hint = {0};

		if (!XGetWindowAttributes(dpy, windows[i], &a)
		    || !a.override_redirect || a.map_state != IsViewable
		    || a.x != m.x || a.y != m.y || a.width != m.w
		    || !XGetClassHint(dpy, windows[i], &hint))
			continue;
		if (hint.res_class && !strcmp(hint.res_class, "dwm"))
			height = a.height;
		XFree(hint.res_name);
		XFree(hint.res_class);
		if (height)
			break;
	}
	XFree(windows);
	return height;
}

void
popup_init(Popup *p, Display *dpy, const Point *point)
{
	static const char *fonts[] = UI_FONTS;
	static const int pairs[][2] = {
		[UiNormal]   = { ThemeFg, ThemeBg },
		[UiSelected] = { ThemeOnAccent, ThemeAccent },
		[UiAccent]   = { ThemeAccent, ThemeBg },
		[UiBorder]   = { ThemeBorder, ThemeBg },
	};
	ThemeColors t;
	MonitorRect m = popup_monitor(dpy, point);
	int bar = topbarheight(dpy, m);

	p->drw = drw_create(dpy, DefaultScreen(dpy), DefaultRootWindow(dpy), 1, 1);
	if (!drw_fontset_create(p->drw, fonts, LENGTH(fonts)))
		die("cannot load popup fonts");
	theme_colors(&t);
	for (int i = 0; i < UiSchemeCount; i++) {
		const char *names[] = { t.c[pairs[i][0]], t.c[pairs[i][1]] };
		p->scheme[i] = drw_scm_create(p->drw, names, 2);
	}
	int fh = p->drw->fonts->h;
	p->row = UI_ROW_HEIGHT(fh);
	p->pad = UI_PADDING(fh);
	p->cell = UI_CELL_WIDTH(fh);
	p->origin = m.x;
	p->monitor_y = m.y;
	p->monitor_h = m.h;
	p->x = point ? point->x : m.x;
	p->win = None;
	p->y = m.y + bar;
	p->span = m.w - 2 * UI_BORDER;
	p->available = (m.h - bar - 2 * (p->pad + UI_BORDER)) / p->row;
}

/* Choose an anchor once. Child pages can only resize the lower edge. */
void
popup_open(Popup *p, char *name, Anchor anchor, int cols, int rows, unsigned int events)
{
	int w = MIN(p->span, cols * p->cell + 2 * p->pad);
	if (rows > p->available || rows < 1 || w < 5 * p->cell)
		die("dwm-control: monitor too small");
	p->width = w;
	p->height = rows * p->row + 2 * p->pad;
	int last = p->origin + p->span - w;
	if (anchor == UiBlock) {
		int x = p->x - w / 2 - UI_BORDER;
		p->x = MAX(p->origin, MIN(last, x));
	} else if (anchor == UiRight)
		p->x = last;
	else
		p->x = p->origin + (p->span - w) / 2;
	if (anchor == UiCenter)
		p->y = p->monitor_y + (p->monitor_h - p->height - 2 * UI_BORDER) / 2;
	else if (anchor == UiBottom)
		p->y = MAX(p->y, p->monitor_y + p->monitor_h - p->height - 2 * UI_BORDER - 2 * p->row);
	drw_resize(p->drw, w, p->height);
	p->win = openwindow(p->drw->dpy, name, p->x, p->y, p->width, p->height,
	                    p->scheme[UiNormal][ColBg].pixel,
	                    p->scheme[UiBorder][ColFg].pixel, events);
}

/* Filtering and confirmations only change the lower edge of the popup. */
void
popup_begin(Popup *p, int rows)
{
	int h = rows * p->row + 2 * p->pad;
	if (h > (int)p->drw->h)
		drw_resize(p->drw, p->width, h);
	if (h != p->height) {
		p->height = h;
		XResizeWindow(p->drw->dpy, p->win, p->width, h);
	}
	drw_setscheme(p->drw, p->scheme[UiNormal]);
	drw_rect(p->drw, 0, 0, p->width, h, 1, 1);
}

void
popup_end(Popup *p)
{
	drw_map(p->drw, p->win, 0, 0, p->width, p->height);
}

void
popup_free(Popup *p)
{
	for (int i = 0; i < UiSchemeCount; i++)
		drw_scm_free(p->drw, p->scheme[i], 2);
	drw_free(p->drw);
}

void
popup_text(Popup *p, int style, int x, int y, int w, const char *s, int center)
{
	if (w <= 0)
		return;
	int tw = center ? (int)drw_fontset_getwidth(p->drw, s) : w;
	drw_setscheme(p->drw, p->scheme[style]);
	drw_text(p->drw, x, y, w, p->row, MAX(0, (w - tw) / 2), s, 0);
}

/* Menus reserve the first row for a heading or a search prompt. */
void
popup_item(Popup *p, int index, int active, const char *icon, const char *label, const char *hint)
{
	int style = active ? UiSelected : UiNormal;
	int y = p->pad + (index + 1) * p->row;
	int x = p->pad + p->cell, end = p->width - 2 * p->pad;

	drw_setscheme(p->drw, p->scheme[style]);
	drw_rect(p->drw, p->pad, y, p->width - 2 * p->pad, p->row, 1, 1);
	popup_text(p, active ? UiSelected : UiAccent, p->pad, y, p->cell, icon, 1);
	if (hint && *hint) {
		int w = drw_fontset_getwidth(p->drw, hint);
		if (end - w - p->pad - x >= (int)drw_fontset_getwidth(p->drw, label)) {
			popup_text(p, active ? UiSelected : UiAccent, end - w, y, w, hint, 0);
			end -= w + p->pad;
		}
	}
	popup_text(p, style, x, y, end - x, label, 0);
}

int
popup_hit(Popup *p, int x, int y)
{
	if (x < p->pad || x >= p->width - p->pad ||
	    y < p->pad + p->row || y >= p->height - p->pad)
		return -1;
	return (y - p->pad) / p->row - 1;
}
