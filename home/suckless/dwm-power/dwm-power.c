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

typedef struct {
	const char *icon, *label, *question;
	char *argv[5];
} Action;

#include "config.h"

enum { Count = LENGTH(actions) };
static Display *dpy;
static Popup ui;
static int selected, pending = -1, preview;

static int
count(void)
{
	return pending < 0 ? Count : 2;
}

static void
draw(void)
{
	const char *title = preview ? "Живлення · Перегляд" : "Живлення";
	if (pending >= 0)
		title = actions[pending].question;
	popup_begin(&ui, count() + 1);
	popup_text(&ui, UiNormal, ui.pad, ui.pad, ui.width - 2 * ui.pad, title, 1);
	if (pending < 0) {
		for (int i = 0; i < Count; i++)
			popup_item(&ui, i, i == selected, actions[i].icon, actions[i].label, actions[i].question ? "›" : NULL);
	} else {
		popup_item(&ui, 0, selected == 0, "×", "Скасувати", "Esc");
		popup_item(&ui, 1, selected == 1, actions[pending].icon, actions[pending].label, NULL);
	}
	popup_end(&ui);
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
				XRaiseWindow(dpy, ui.win);
			continue;
		case MotionNotify:
			i = popup_hit(&ui, ev.xmotion.x, ev.xmotion.y);
			if (pending < 0 && i >= 0 && i != selected) {
				selected = i;
				draw();
			}
			continue;
		case ButtonPress:
			if (ev.xbutton.x < 0 || ev.xbutton.x >= ui.width
			    || ev.xbutton.y < 0 || ev.xbutton.y >= ui.height)
				return -1;
			/* A double click on Reboot or Power must not confirm it. */
			if (pending >= 0 && (unsigned int)(ev.xbutton.time - opened) < 500)
				continue;
			i = popup_hit(&ui, ev.xbutton.x, ev.xbutton.y);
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
			case XK_Up: case XK_k: case XK_Left: case XK_h: case XK_ISO_Left_Tab:
				selected = (selected + count() - 1) % count();
				draw();
				continue;
			case XK_Tab:
				if (ev.xkey.state & ShiftMask) {
					selected = (selected + count() - 1) % count();
					draw();
					continue;
				}
				/* fall through */
			case XK_Down: case XK_j: case XK_Right: case XK_l:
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
	int choice;

	if (argc == 2 && !strcmp(argv[1], "--preview"))
		preview = 1;
	else if (argc != 1)
		die("usage: dwm-power [--preview]");
	setlocale(LC_CTYPE, "");
	if (!(dpy = XOpenDisplay(NULL)))
		die("dwm-power: cannot open display");
	popup_init(&ui, dpy);
	popup_open(&ui, "dwm-power", UiCenter, 7, Count + 1, ButtonPressMask | PointerMotionMask);
	choice = run();
	popup_free(&ui);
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
