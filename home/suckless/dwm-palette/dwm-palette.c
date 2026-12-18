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

typedef struct {
	const char *icon, *label, *shortcut, *aliases;
	char *argv[6];
} Command;

#include "config.h"

enum { Count = LENGTH(commands) };
static Display *dpy;
static Popup ui;
static int rows;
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
draw(void)
{
	char input[sizeof query * 2];
	int start = ui.pad + ui.cell, end = ui.width - 2 * ui.pad;
	int visible = MAX(1, MIN(rows, total));

	popup_begin(&ui, visible + 1);
	popup_text(&ui, UiAccent, ui.pad, ui.pad, ui.cell, "", 1);
	if (preview) {
		int w = drw_fontset_getwidth(ui.drw, "Перегляд");
		popup_text(&ui, UiAccent, end - w, ui.pad, w, "Перегляд", 0);
		end -= w + ui.pad;
	}
	snprintf(input, sizeof input, "%ls", query);
	const char *s = input;
	while (*s && (int)drw_fontset_getwidth(ui.drw, s) + 2 > end - start) {
		s++;
		while ((*s & 0xc0) == 0x80)
			s++;
	}
	popup_text(&ui, UiNormal, start, ui.pad, end - start,
	           *query ? s : "Пошук команд…", 0);
	if (*query) {
		int x = start + drw_fontset_getwidth(ui.drw, s);
		int h = ui.drw->fonts->h;
		drw_setscheme(ui.drw, ui.scheme[UiAccent]);
		drw_rect(ui.drw, x, ui.pad + (ui.row - h) / 2, 2, h, 1, 0);
	}
	if (!total)
		popup_item(&ui, 0, 0, "–", "Команд не знайдено", NULL);
	for (int i = first; i < total && i < first + rows; i++) {
		const Command *c = &commands[matches[i]];
		popup_item(&ui, i - first, i == selected, c->icon, c->label, c->shortcut);
	}
	popup_end(&ui);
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
			int hit = popup_hit(&ui, x, y);
			int i = first + hit;
			if (click && (x < 0 || x >= ui.width || y < 0 || y >= ui.height))
				return -1;
			if (click && (ev.xbutton.button == Button4 || ev.xbutton.button == Button5))
				move(ev.xbutton.button == Button4 ? -1 : 1);
			else if (hit >= 0 && i < total) {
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
	popup_init(&ui, dpy);
	rows = MIN(maxrows, ui.available - 1);
	if (rows < 1)
		die("dwm-palette: monitor too small");
	popup_open(&ui, "dwm-palette", UiCenter, 11, rows + 1, ButtonPressMask | PointerMotionMask);
	XIC ic = XCreateIC(im, XNInputStyle, XIMPreeditNothing | XIMStatusNothing,
	                  XNClientWindow, ui.win, XNFocusWindow, ui.win, NULL);
	if (!ic)
		die("dwm-palette: cannot create input context");
	XSetICFocus(ic);
	int choice = run(ic);
	XDestroyIC(ic);
	XCloseIM(im);
	popup_free(&ui);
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
