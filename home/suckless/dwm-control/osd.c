/* Transient feedback for the volume and brightness keys. See LICENSE. */
#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <X11/Xlib.h>
#include <X11/Xft/Xft.h>
#include <X11/extensions/shape.h>
#include "drw.h"
#include "popup.h"
#include "util.h"
#include "modules.h"

static long long
milliseconds(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static void
paint(Popup *p, const char *icon, const char *value, int percent)
{
	int x = p->pad + p->cell;
	int y = p->pad + p->row / 2;
	int right = p->width - p->pad;
	int label = drw_fontset_getwidth(p->drw, value);
	int length = right - label - p->pad - x;

	popup_begin(p, 1);
	popup_text(p, UiAccent, p->pad, p->pad, p->cell, icon, 1);
	popup_text(p, UiNormal, right - label, p->pad, label, value, 0);
	drw_setscheme(p->drw, p->scheme[UiBorder]);
	drw_rect(p->drw, x, y - 1, length, 3, 1, 0);
	drw_setscheme(p->drw, p->scheme[UiAccent]);
	if (percent)
		drw_rect(p->drw, x, y - 1, MAX(1, length * percent / 100), 3, 1, 0);
	popup_end(p);
}

int
osd(const char *kind, const char *level)
{
	int light = !strcmp(kind, "brightness");
	int muted = !light && !strcmp(level, "muted");
	char *end, value[16];
	long n = strtol(level, &end, 10);
	if ((!light && strcmp(kind, "volume")) ||
	    (!muted && (level == end || *end || n < 0 || n > 100)))
		die("usage: dwm-control osd volume|brightness 0..100 (or volume muted)");
	snprintf(value, sizeof value, "%ld%%", n);
	const char *icon = light ? "" : muted ? "" : "";
	Display *dpy = XOpenDisplay(NULL);
	if (!dpy)
		return 1;
	Popup p;
	popup_init(&p, dpy, NULL);
	popup_open(&p, "dwm-osd", UiBottom, 7, 1, 0);

	int event, error;
	if (XShapeQueryExtension(dpy, &event, &error))
		XShapeCombineRectangles(dpy, p.win, ShapeInput, 0, 0, NULL, 0, ShapeSet, Unsorted);
	/* The next key press replaces this overlay without grabbing input. */
	Atom owner = XInternAtom(dpy, "_DWM_CONTROL_OSD", False);
	XSetSelectionOwner(dpy, owner, p.win, CurrentTime);
	paint(&p, icon, muted ? "Вимк." : value, n);
	long long deadline = milliseconds() + 1300;
	struct pollfd fd = { .fd = ConnectionNumber(dpy), .events = POLLIN };
	for (;;) {
		int ms = deadline - milliseconds();
		if (ms <= 0)
			break;
		if (!XPending(dpy)) {
			if (poll(&fd, 1, ms) < 0 && errno != EINTR)
				break;
			continue;
		}
		XEvent ev;
		XNextEvent(dpy, &ev);
		if (ev.type == SelectionClear)
			break;
		if (ev.type == Expose && !ev.xexpose.count)
			paint(&p, icon, muted ? "Вимк." : value, n);
	}
	popup_free(&p);
	XCloseDisplay(dpy);
	return 0;
}
