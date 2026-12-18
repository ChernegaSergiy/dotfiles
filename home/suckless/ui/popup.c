/* See LICENSE file for copyright and license details. */
#include <time.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/Xinerama.h>
#include "popup.h"
#include "util.h"

MonitorRect
popup_monitor(Display *dpy)
{
	int screen = DefaultScreen(dpy), n = 0, x = 0, y = 0, dx, dy;
	MonitorRect r = { 0, 0, DisplayWidth(dpy, screen), DisplayHeight(dpy, screen) };
	XineramaScreenInfo *info = XineramaQueryScreens(dpy, &n);
	Window root, child;
	unsigned int mask;

	if (info) {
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

Window
popup_open(Display *dpy, char *name, int x, int y, int w, int h,
           unsigned long bg, unsigned long border, unsigned int buttons)
{
	XSetWindowAttributes a = {
		.override_redirect = True, .background_pixel = bg, .border_pixel = border,
		.event_mask = ExposureMask | KeyPressMask | VisibilityChangeMask,
	};
	XClassHint hint = { name, name };
	Window win = XCreateWindow(dpy, DefaultRootWindow(dpy), x, y, w, h, 1,
		CopyFromParent, CopyFromParent, CopyFromParent,
		CWOverrideRedirect | CWBackPixel | CWBorderPixel | CWEventMask, &a);
	struct timespec delay = { .tv_nsec = 1000000 };
	int keyboard = 0, pointer = 0;

	XSetClassHint(dpy, win, &hint);
	XStoreName(dpy, win, name);
	XMapRaised(dpy, win);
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
