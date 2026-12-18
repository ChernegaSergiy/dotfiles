/* dwm-power - keyboard and pointer driven session menu.
 * See LICENSE file for copyright and license details. */
#include <locale.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <X11/Xlib.h>
#include <X11/Xft/Xft.h>
#include <X11/keysym.h>
#include "drw.h"
#include "popup.h"
#include "util.h"
#include "../theme.h"

typedef struct {
	const char *icon, *label, *question;
	char *argv[5];
} Action;

#include "config.h"

enum { Normal, Selected, Accent, Border, SchemeCount };
enum { Count = LENGTH(actions) };
static Display *dpy;
static Window win;
static Drw *drw;
static Fnt *textfont, *iconfont;
static Clr *scheme[SchemeCount];
static int width, height, pad, gap, top, tileh;
static int selected, pending = -1, preview;

static int
count(void)
{
	return pending < 0 ? Count : 2;
}

static int
tilewidth(void)
{
	return (width - 2 * pad + gap) / count() - gap;
}

static void
center(int x, int y, int w, int h, const char *s)
{
	int tw = drw_fontset_getwidth(drw, s);

	drw_text(drw, x, y, w, h, MAX(0, (w - tw) / 2), s, 0);
}

static void
draw(void)
{
	int w = tilewidth(), line = textfont->h;
	const char *title = pending < 0 ? "Живлення" : actions[pending].question;
	const char *hint = pending < 0 ? "← →  Вибір     Enter  Виконати     Esc  Закрити"
	                              : "Незбережені зміни можуть бути втрачені";

	drw_setscheme(drw, scheme[Normal]);
	drw_rect(drw, 0, 0, width, height, 1, 1);
	center(0, pad, width, line, title);
	for (int i = 0; i < count(); i++) {
		int x = pad + i * (w + gap);
		drw_setscheme(drw, scheme[i == selected ? Selected : Normal]);
		drw_rect(drw, x, top, w, tileh, 1, 1);
		if (pending < 0) {
			if (i != selected)
				drw_setscheme(drw, scheme[Accent]);
			drw_setfontset(drw, iconfont);
			center(x, top + gap, w, tileh - line - 3 * gap, actions[i].icon);
			drw_setfontset(drw, textfont);
			drw_setscheme(drw, scheme[i == selected ? Selected : Normal]);
			center(x, top + tileh - line - 2 * gap, w, line, actions[i].label);
		} else {
			center(x, top, w, tileh, i ? actions[pending].label : "Скасувати");
		}
		if (i != selected) {
			drw_setscheme(drw, scheme[Border]);
			drw_rect(drw, x, top, w, tileh, 0, 0);
		}
	}
	drw_setscheme(drw, scheme[Normal]);
	center(0, height - pad - line, width, line, preview ? "PREVIEW  ·  Дії вимкнено" : hint);
	drw_map(drw, win, 0, 0, width, height);
}

static int
hit(int x, int y)
{
	int step = tilewidth() + gap;

	x -= pad;
	if (y < top || y >= top + tileh || x < 0 || x / step >= count()
	    || x % step >= tilewidth())
		return -1;
	return x / step;
}

static int
run(void)
{
	XEvent ev;
	Time opened = 0;
	int i;

	draw();
	for (;;) {
		XNextEvent(dpy, &ev);
		switch (ev.type) {
		case Expose:
			if (!ev.xexpose.count)
				draw();
			continue;
		case VisibilityNotify:
			if (ev.xvisibility.state != VisibilityUnobscured)
				XRaiseWindow(dpy, win);
			continue;
		case MotionNotify:
			i = hit(ev.xmotion.x, ev.xmotion.y);
			if (pending < 0 && i >= 0 && i != selected) {
				selected = i;
				draw();
			}
			continue;
		case ButtonPress:
			if (ev.xbutton.x < 0 || ev.xbutton.x >= width
			    || ev.xbutton.y < 0 || ev.xbutton.y >= height)
				return -1;
			/* A double click on Reboot or Power must not confirm it. */
			if (pending >= 0 && (unsigned int)(ev.xbutton.time - opened) < 500)
				continue;
			i = hit(ev.xbutton.x, ev.xbutton.y);
			if (ev.xbutton.button != Button1 || i < 0)
				continue;
			selected = i;
			break;
		case KeyPress:
			switch (XLookupKeysym(&ev.xkey, 0)) {
			case XK_Escape:
				if (pending < 0)
					return -1;
				selected = 0;
				break;
			case XK_Left: case XK_h:
				selected = (selected + count() - 1) % count();
				draw();
				continue;
			case XK_Right: case XK_l: case XK_Tab:
				selected = (selected + 1) % count();
				draw();
				continue;
			case XK_Return: case XK_KP_Enter:
				break;
			default:
				continue;
			}
			break;
		default:
			continue;
		}

		if (pending >= 0) {
			if (selected)
				return pending;
			selected = pending;
			pending = -1;
		} else if (actions[selected].question) {
			opened = ev.type == ButtonPress ? ev.xbutton.time : ev.xkey.time;
			pending = selected;
			selected = 0;
		} else {
			return selected;
		}
		draw();
	}
}

int
main(int argc, char **argv)
{
	ThemeColors t;
	MonitorRect m;
	int choice, w = 0;
	const int pairs[][2] = {
		[Normal] = { ThemeFg, ThemeBg }, [Selected] = { ThemeOnAccent, ThemeAccent },
		[Accent] = { ThemeAccent, ThemeBg }, [Border] = { ThemeBorder, ThemeBg },
	};

	if (argc == 2 && !strcmp(argv[1], "--preview"))
		preview = 1;
	else if (argc != 1)
		die("usage: dwm-power [--preview]");
	setlocale(LC_CTYPE, "");
	if (!(dpy = XOpenDisplay(NULL)))
		die("dwm-power: cannot open display");
	m = popup_monitor(dpy);
	drw = drw_create(dpy, DefaultScreen(dpy), DefaultRootWindow(dpy), 1, 1);
	iconfont = drw_fontset_create(drw, icons, LENGTH(icons));
	textfont = drw_fontset_create(drw, fonts, LENGTH(fonts));
	if (!iconfont || !textfont)
		die("dwm-power: cannot load fonts");
	theme_colors(&t);
	for (int i = 0; i < SchemeCount; i++) {
		const char *names[] = { t.c[pairs[i][0]], t.c[pairs[i][1]] };
		scheme[i] = drw_scm_create(drw, names, 2);
	}
	pad = textfont->h;
	gap = MAX(2, pad / 2);
	for (int i = 0; i < Count; i++) {
		int tw = drw_fontset_getwidth(drw, actions[i].label);
		w = MAX(w, tw + 2 * pad);
	}
	width = MIN(m.w - 2, 2 * pad + Count * w + (Count - 1) * gap);
	top = 3 * pad;
	tileh = iconfont->h + 4 * pad;
	height = top + tileh + 3 * pad;
	if (tilewidth() <= 0 || height + 2 > m.h)
		die("dwm-power: monitor too small");
	drw_resize(drw, width, height);
	win = popup_open(dpy, "dwm-power", m.x + (m.w - width - 2) / 2,
	                 m.y + (m.h - height - 2) / 2, width, height,
	                 scheme[Normal][ColBg].pixel, scheme[Border][ColFg].pixel,
	                 ButtonPressMask | PointerMotionMask);
	choice = run();
	for (int i = 0; i < SchemeCount; i++)
		drw_scm_free(drw, scheme[i], 2);
	drw_fontset_free(iconfont);
	drw_free(drw);
	XCloseDisplay(dpy);
	if (choice < 0)
		return 0;
	if (preview) {
		puts(actions[choice].label);
		return 0;
	}
	execvp(actions[choice].argv[0], actions[choice].argv);
	perror(actions[choice].argv[0]);
	return 1;
}
