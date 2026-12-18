/* dwm-palette - searchable desktop commands. See LICENSE. */
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <wchar.h>
#include <wctype.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xft/Xft.h>
#include <X11/keysym.h>
#include "drw.h"
#include "popup.h"
#include "util.h"
#include "../theme.h"

typedef struct {
	const char *icon, *label, *shortcut, *aliases;
	char *argv[6];
} Command;

#include "config.h"

enum { Normal, Focus, Accent, Border, Input, NSchemes };
enum { Count = LENGTH(commands) };
static Display *dpy;
static Window win;
static Drw *drw;
static Clr *scheme[NSchemes];
static int width, height, row, top, pad, rows;
static int matches[Count], total, first, selected, preview;
static wchar_t keys[Count][256], query[64];

static void
indexcommands(void)
{
	for (int i = 0; i < Count; i++) {
		const Command *c = &commands[i];
		int n = swprintf(keys[i], LENGTH(keys[i]), L"%s %s %s",
		                 c->label, c->shortcut, c->aliases);
		if (n < 0)
			die("dwm-palette: invalid command text (use a UTF-8 locale)");
		for (int j = 0; j < n; j++)
			keys[i][j] = towlower(keys[i][j]);
	}
}

/* Match all words in any order, preferring prefixes of visible labels. */
static void
filter(void)
{
	wchar_t lower[LENGTH(query)], *word, *state;
	int keep[Count], prefix[Count];

	size_t len = wcslen(query);
	for (size_t i = 0; i <= len; i++)
		lower[i] = towlower(query[i]);
	for (int i = 0; i < Count; i++) {
		keep[i] = 1;
		prefix[i] = !wcsncmp(keys[i], lower, len);
	}
	for (word = wcstok(lower, L" ", &state); word; word = wcstok(NULL, L" ", &state))
		for (int i = 0; i < Count; i++)
			if (!wcsstr(keys[i], word))
				keep[i] = 0;
	first = selected = total = 0;
	for (int p = 1; p >= 0; p--)
		for (int i = 0; i < Count; i++)
			if (keep[i] && prefix[i] == p)
				matches[total++] = i;
}

static void
text(int style, int x, int y, int w, int h, const char *s)
{
	if (w > 0) {
		drw_setscheme(drw, scheme[style]);
		drw_text(drw, x, y, w, h, 0, s, 0);
	}
}

static void
box(int style, int x, int y, int w, int h, int filled)
{
	drw_setscheme(drw, scheme[style]);
	drw_rect(drw, x, y, w, h, filled, filled);
}

/* Draw shortcuts from the right edge, one key per cap. */
static int
shortcut(int style, int right, int y, const char *keys)
{
	char copy[80], *key;

	snprintf(copy, sizeof copy, "%s", keys);
	while (*copy) {
		key = strrchr(copy, ' ');
		if (key)
			*key++ = '\0';
		else
			key = copy;
		int w = drw_fontset_getwidth(drw, key) + 10;
		right -= w;
		text(style, right + 5, y, w - 8, row, key);
		box(style == Focus ? Focus : Border, right, y + 3, w, row - 6, 0);
		right -= 3;
		if (key == copy)
			break;
	}
	return right;
}

static void
draw(void)
{
	char input[sizeof query * 2];
	int visible = MAX(1, MIN(rows, total));
	int h = top + visible * row + pad;
	int label = 2 * pad + row;
	int right = width - 3 * pad;
	int field = top - 2 * pad;
	int end = width - 3 * pad;

	if (height != h) {
		height = h;
		XResizeWindow(dpy, win, width, height);
	}
	box(Normal, 0, 0, width, height, 1);
	box(Input, pad, pad, width - 2 * pad, field, 1);
	box(Accent, pad, pad, width - 2 * pad, field, 0);
	text(Input, 2 * pad, pad + 1, row, field - 2, ">");
	if (preview) {
		int w = drw_fontset_getwidth(drw, "Preview");
		text(Input, end - w, pad + 1, w + 1, field - 2, "Preview");
		end -= w + 2 * pad;
	}
	int start = 2 * pad + drw_fontset_getwidth(drw, ">") + 2;
	snprintf(input, sizeof input, "%ls", query);
	const char *s = input;
	while (*s && (int)drw_fontset_getwidth(drw, s) + 3 > end - start) {
		s++;
		while ((*s & 0xc0) == 0x80)
			s++;
	}
	text(Input, start, pad + 1, end - start, field - 2, s);
	box(Input, start + drw_fontset_getwidth(drw, s), pad + 5, 1, field - 10, 0);

	if (!total)
		text(Normal, label, top, right - label, row, "Команд не знайдено");
	for (int i = first; i < total && i < first + rows; i++) {
		const Command *c = &commands[matches[i]];
		int y = top + (i - first) * row, style = i == selected ? Focus : Normal;
		box(style, pad, y, width - 2 * pad, row, 1);
		text(style, 2 * pad, y, row, row, c->icon);
		int limit = right;
		if (width >= 24 * (int)drw->fonts->h)
			limit = shortcut(style, right, y, c->shortcut) - pad;
		text(style, label, y, limit - label, row, c->label);
	}
	drw_map(drw, win, 0, 0, width, height);
}

static void
move(int delta)
{
	if (!total)
		return;
	selected = (selected + delta + total) % total;
	if (selected < first)
		first = selected;
	if (selected >= first + rows)
		first = selected - rows + 1;
}

static int
run(XIC ic)
{
	XEvent ev;
	KeySym key;
	Status status;
	wchar_t buf[32];

	filter();
	draw();
	for (;;) {
		XNextEvent(dpy, &ev);
		if (XFilterEvent(&ev, None))
			continue;
		if (ev.type == ButtonPress || ev.type == MotionNotify) {
			int click = ev.type == ButtonPress;
			int x = click ? ev.xbutton.x : ev.xmotion.x;
			int y = click ? ev.xbutton.y : ev.xmotion.y;
			int i = first + (y - top) / row;
			if (click && (x < 0 || x >= width || y < 0 || y >= height))
				return -1;
			if (click && (ev.xbutton.button == Button4 || ev.xbutton.button == Button5))
				move(ev.xbutton.button == Button4 ? -1 : 1);
			else if (x >= pad && x < width - pad && y >= top && i < first + rows && i < total) {
				if (click && ev.xbutton.button == Button1)
					return matches[i];
				if (selected == i)
					continue;
				selected = i;
			} else
				continue;
		} else if (ev.type == KeyPress) {
			int n = XwcLookupString(ic, &ev.xkey, buf, LENGTH(buf), &key, &status);
			size_t len = wcslen(query);
			if (status == XBufferOverflow || status == XLookupNone)
				continue;
			if (status == XLookupChars)
				key = NoSymbol;
			switch (key) {
			case XK_Escape: return -1;
			case XK_Return: case XK_KP_Enter:
				if (total)
					return matches[selected];
				break;
			case XK_Up: case XK_ISO_Left_Tab: move(-1); break;
			case XK_Down: case XK_Tab: move(1); break;
			case XK_BackSpace:
				if (len)
					query[len - 1] = 0;
				filter();
				break;
			default:
				if ((ev.xkey.state & ControlMask) && key == XK_u)
					query[0] = 0;
				else if (n > 0 && iswprint(buf[0]) && len + n < LENGTH(query)) {
					wmemcpy(query + len, buf, n);
					query[len + n] = 0;
				} else
					continue;
				filter();
			}
		} else if (ev.type != Expose || ev.xexpose.count)
			continue;
		draw();
	}
}

int
main(int argc, char **argv)
{
	ThemeColors theme;
	const int pairs[][2] = {
		[Normal] = { ThemeFg, ThemeBg }, [Focus] = { ThemeOnAccent, ThemeAccent },
		[Accent] = { ThemeAccent, ThemeBg }, [Border] = { ThemeBorder, ThemeBg },
		[Input] = { ThemeFg, ThemeStBg },
	};

	if (argc == 2 && !strcmp(argv[1], "--preview"))
		preview = 1;
	else if (argc != 1)
		die("usage: dwm-palette [--preview]");
	setlocale(LC_CTYPE, "");
	indexcommands();
	if (!(dpy = XOpenDisplay(NULL)))
		die("dwm-palette: cannot open display");
	XSetLocaleModifiers("@im=none");
	XIM im = XOpenIM(dpy, NULL, NULL, NULL);
	if (!im)
		die("dwm-palette: cannot open input method");
	MonitorRect m = popup_monitor(dpy);
	drw = drw_create(dpy, DefaultScreen(dpy), DefaultRootWindow(dpy), 1, 1);
	if (!drw_fontset_create(drw, fonts, LENGTH(fonts)))
		die("dwm-palette: cannot load fonts");
	theme_colors(&theme);
	for (int i = 0; i < NSchemes; i++) {
		const char *names[] = { theme.c[pairs[i][0]], theme.c[pairs[i][1]] };
		scheme[i] = drw_scm_create(drw, names, 2);
	}
	int line = drw->fonts->h;
	int offset = MIN(m.h / 12, 3 * line);
	pad = MAX(4, line / 3);
	row = line + pad + 2;
	top = row + 2 * pad + 2;
	width = MIN(600, m.w - 2);
	rows = MIN(maxrows, (m.h - offset - top - pad - 2) / row);
	if (rows < 1 || width < 12 * line)
		die("dwm-palette: screen too small");
	height = top + rows * row + pad;
	drw_resize(drw, width, height);
	win = popup_open(dpy, "dwm-palette", m.x + (m.w - width - 2) / 2,
	                 m.y + offset, width, height,
	                 scheme[Normal][ColBg].pixel, scheme[Border][ColFg].pixel,
	                 ButtonPressMask | PointerMotionMask);
	XIC ic = XCreateIC(im, XNInputStyle, XIMPreeditNothing | XIMStatusNothing,
	                  XNClientWindow, win, XNFocusWindow, win, NULL);
	if (!ic)
		die("dwm-palette: cannot create input context");
	XSetICFocus(ic);
	int choice = run(ic);
	XDestroyIC(ic);
	XCloseIM(im);
	for (int i = 0; i < NSchemes; i++)
		drw_scm_free(drw, scheme[i], 2);
	drw_free(drw);
	XCloseDisplay(dpy);
	if (choice < 0)
		return 0;
	const Command *c = &commands[choice];
	if (preview) {
		puts(c->label);
		return 0;
	}
	execvp(c->argv[0], c->argv);
	perror(c->argv[0]);
	return 1;
}
