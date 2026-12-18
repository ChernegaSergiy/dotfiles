/* dwm-control - interactive desktop controls. See LICENSE. */
#include <errno.h>
#include <limits.h>
#include <locale.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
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
#include "modules.h"
#include "config.h"

typedef struct {
	char action[24], id[256], icon[16], label[512], hint[256];
	int percent;
	const char *keywords;
	const Command *command;
} Item;

static Display *dpy;
static Popup ui;
static Item items[128];
static int visible[LENGTH(items)], count, total, rows, first, selected, page, preview;
static wchar_t query[64];
static struct { int page, selected; wchar_t query[64]; } history[PageCount];
static int depth, saved;
static wchar_t saved_query[LENGTH(query)];
static const Command *confirm, *chosen;
static long long opened;
static char backend[PATH_MAX], output[65536];
static size_t used;
static int fd = -1, loading, acting, failed;
static pid_t pid;
static long long refresh;
static int dirty = 1, queued, theme_changed;
static Item pending;
static char operation[16];
static int applying_theme;

static long long
now(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static int
pageid(const char *id)
{
	for (size_t i = 0; i < LENGTH(pages); i++)
		if (!strcmp(id, pages[i].id))
			return i;
	return -1;
}

static void
filter(void)
{
	wchar_t key[1024], words[LENGTH(query)];
	total = 0;
	for (int i = 0; i < count; i++) {
		Item *r = &items[i];
		if (*query) {
			const char *extra = r->keywords;
			int id = pageid(r->id);
			if (!extra && id >= 0)
				extra = pages[id].keywords;
			int n = swprintf(key, LENGTH(key), L"%s %s %s %s %s", r->label,
			                  r->hint, r->action, r->id, extra ? extra : "");
			if (n < 0)
				continue;
			for (int j = 0; j < n; j++)
				key[j] = towlower(key[j]);
			wcscpy(words, query);
			wchar_t *state, *word = wcstok(words, L" ", &state);
			while (word && wcsstr(key, word))
				word = wcstok(NULL, L" ", &state);
			if (word)
				continue;
		}
		visible[total++] = i;
	}
	selected = MAX(0, MIN(selected, total - 1));
	first = MIN(first, MAX(0, total - rows));
	first = MIN(first, selected);
	first = MAX(first, selected - rows + 1);
}

static void
parse(void)
{
	char *rest = output, *line;
	count = 0;
	while (count < (int)LENGTH(items) && (line = strsep(&rest, "\n"))) {
		Item *r = &items[count];
		*r = (Item){0};
		char *fields[] = { r->action, r->id, r->icon, r->label, r->hint };
		size_t sizes[] = { sizeof r->action, sizeof r->id, sizeof r->icon,
		                   sizeof r->label, sizeof r->hint };
		for (size_t i = 0; i < LENGTH(fields); i++) {
			char *value = strsep(&line, "\t");
			if (!value || strlen(value) >= sizes[i]) {
				line = NULL;
				break;
			}
			strcpy(fields[i], value);
		}
		if (line && !strchr(line, '\t') && sscanf(line, "%d", &r->percent) == 1)
			count++;
	}
	filter();
}

/* Keep slow device queries off the X event loop. Only one child runs at once. */
static void
start(const Item *action, const char *op)
{
	int fds[2];
	if (pipe(fds) < 0 || (pid = fork()) < 0)
		die("dwm-control: fork:");
	if (!pid) {
		close(fds[0]);
		dup2(fds[1], STDOUT_FILENO);
		close(fds[1]);
		if (action)
			execlp("timeout", "timeout", "12", backend, "act",
			       action->action, action->id, op, (char *)NULL);
		else
			execlp("timeout", "timeout", "5", backend, "list", pages[page].id, (char *)NULL);
		_exit(127);
	}
	close(fds[1]);
	fd = fds[0];
	used = 0;
	loading = page;
	acting = action != NULL;
	applying_theme = action && !strcmp(action->action, "theme");
}

static void
receive(void)
{
	char buf[4096];
	int status;
	ssize_t n = read(fd, buf, sizeof buf);
	if (n > 0) {
		size_t chunk = MIN((size_t)n, sizeof output - used - 1);
		memcpy(output + used, buf, chunk);
		used += chunk;
		return;
	}
	if (n < 0 && errno == EINTR)
		return;
	close(fd);
	fd = -1;
	while (waitpid(pid, &status, 0) < 0)
		if (errno != EINTR)
			die("dwm-control: waitpid:");
	int ok = WIFEXITED(status) && !WEXITSTATUS(status);
	theme_changed = applying_theme && ok;
	dirty = 1;
	refresh = now() + refresh_ms;
	if (acting || loading != page) {
		failed = acting && !ok;
		acting = 0;
		refresh = 0;
	} else if (ok) {
		output[used] = 0;
		parse();
	} else {
		count = 0;
		filter();
		failed = 1;
	}
}

static int
sliderleft(const Item *r)
{
	int x = ui.width - 2 * ui.pad - 6 * ui.cell;
	if (r->percent < 0 || x < ui.cell + 2 * ui.pad + (int)drw_fontset_getwidth(ui.drw, r->label))
		return -1;
	return x;
}

static void
draw(void)
{
	char title[512];
	int n = MAX(1, MIN(rows, total));
	const char *hint = preview ? "Перегляд" : acting ? "…" : failed ? "Помилка" : "";
	if (!*hint && !*query && total && items[visible[selected]].percent >= 0)
		hint = "− / +";
	int w = drw_fontset_getwidth(ui.drw, hint);
	int end = ui.width - 2 * ui.pad;
	popup_begin(&ui, n + 1);
	if (confirm) {
		hint = "";
		w = 0;
		snprintf(title, sizeof title, "%s", confirm->question);
	} else if (*query)
		snprintf(title, sizeof title, "%ls", query);
	else
		snprintf(title, sizeof title, "%s", pages[page].title);
	popup_text(&ui, UiAccent, ui.pad, ui.pad, ui.cell, depth || confirm || *query ? "←" : pages[page].icon, 1);
	int start = ui.pad + ui.cell, room = end - start - ui.pad - w;
	const char *text = title;
	if (*query) {
		while (*text && (int)drw_fontset_getwidth(ui.drw, text) + 2 > room) {
			text++;
			while ((*text & 0xc0) == 0x80)
				text++;
		}
	}
	popup_text(&ui, UiNormal, start, ui.pad, room, text, 0);
	if (*query) {
		int x = start + drw_fontset_getwidth(ui.drw, text);
		int h = ui.drw->fonts->h;
		drw_setscheme(ui.drw, ui.scheme[UiAccent]);
		drw_rect(ui.drw, x, ui.pad + (ui.row - h) / 2, 2, h, 1, 0);
	}
	popup_text(&ui, UiAccent, end - w, ui.pad, w, hint, 0);
	if (!total)
		popup_item(&ui, 0, 0, "–", count ? "Нічого не знайдено" :
		           fd >= 0 ? "Завантаження…" : "Немає даних", NULL);
	for (int i = first; i < total && i < first + rows; i++) {
		Item *r = &items[visible[i]];
		int active = i == selected;
		popup_item(&ui, i - first, active, r->icon, r->label, r->hint);
		int x = sliderleft(r);
		if (x < 0)
			continue;
		int y = ui.pad + (i - first + 1) * ui.row + ui.row / 2;
		int len = 3 * ui.cell;
		drw_setscheme(ui.drw, ui.scheme[active ? UiSelected : UiAccent]);
		drw_rect(ui.drw, x, y, len, 1, 1, 0);
		int pos = len * MIN(100, r->percent) / 100;
		if (pos)
			drw_rect(ui.drw, x, y - 1, pos, 3, 1, 0);
		drw_rect(ui.drw, x + pos - 2, y - 4, 4, 9, 1, 0);
	}
	if (total > rows) {
		int track = rows * ui.row;
		int thumb = MAX(3, track * rows / total);
		int y = ui.pad + ui.row + first * (track - thumb) / (total - rows);
		drw_setscheme(ui.drw, ui.scheme[UiAccent]);
		drw_rect(ui.drw, ui.width - ui.pad / 2, y, 2, thumb, 1, 0);
	}
	popup_end(&ui);
}

static void
additem(const char *action, const char *id, const char *icon, const char *label,
        const char *hint, const char *keywords, const Command *command)
{
	if (count == (int)LENGTH(items))
		die("dwm-control: too many commands");
	Item *r = &items[count++];
	*r = (Item){ .percent = -1, .keywords = keywords, .command = command };
	snprintf(r->action, sizeof r->action, "%s", action);
	snprintf(r->id, sizeof r->id, "%s", id);
	snprintf(r->icon, sizeof r->icon, "%s", icon);
	snprintf(r->label, sizeof r->label, "%s", label);
	snprintf(r->hint, sizeof r->hint, "%s", hint);
}

static void
static_page(void)
{
	count = 0;
	if (confirm) {
		additem("cancel", "-", "×", "Скасувати", "Esc", "", NULL);
		additem("confirm", "-", confirm->icon, confirm->label, "", "", confirm);
	} else {
		if (page == Search) {
			for (int i = 0; i < PageCount; i++)
				if (i != Search)
					additem("page", pages[i].id, pages[i].icon, pages[i].title,
					        "›", pages[i].keywords, NULL);
		}
		const Command *cmd = page == Power ? power : commands;
		size_t n = page == Power ? LENGTH(power) : LENGTH(commands);
		for (size_t i = 0; i < n; i++)
			additem("command", "-", cmd[i].icon, cmd[i].label, cmd[i].hint,
			        cmd[i].keywords, cmd + i);
	}
	filter();
}

static void
enter(int next, int index, const wchar_t *search)
{
	page = next;
	selected = index;
	first = total = count = failed = 0;
	wcscpy(query, search);
	refresh = 0;
	dirty = 1;
	if (page == Calendar)
		calendar_init(&ui, depth > 0);
	else if (page == Power || page == Search)
		static_page();
}

static void
navigate(int next)
{
	if (next < 0 || next == page)
		return;
	if (next == Calendar && (ui.available < CalendarRows || ui.width < CalendarCols * ui.cell + 2 * ui.pad)) {
		failed = 1;
		return;
	}
	/* Main and search link to each other. Never grow a cycle in history. */
	for (int i = 0; i < depth; i++) {
		if (history[i].page == next) {
			depth = i;
			enter(next, history[i].selected, history[i].query);
			return;
		}
	}
	history[depth].page = page;
	history[depth].selected = selected;
	wcscpy(history[depth].query, query);
	depth++;
	enter(next, 0, L"");
}

static int
back(void)
{
	if (confirm) {
		confirm = NULL;
		selected = saved;
		wcscpy(query, saved_query);
		static_page();
	} else if (*query) {
		query[0] = 0;
		selected = first = 0;
		filter();
	} else if (depth) {
		depth--;
		enter(history[depth].page, history[depth].selected, history[depth].query);
	} else
		return 1;
	return 0;
}

static void
move(int delta)
{
	if (total) {
		selected = (selected + total + delta) % total;
		filter();
	}
}

/* Return a launcher name only when the popup must release its grabs first. */
static const char *
activate(int delta, int value)
{
	if (!total)
		return NULL;
	Item *r = &items[visible[selected]];
	if (!strcmp(r->action, "cancel")) {
		back();
		return NULL;
	}
	if (r->command && !delta) {
		const Command *command = r->command;
		if (command->question && !confirm) {
			confirm = command;
			opened = now();
			saved = selected;
			wcscpy(saved_query, query);
			selected = first = 0;
			query[0] = 0;
			static_page();
			return NULL;
		}
		chosen = command;
		return "command";
	}
	if (!strcmp(r->action, "page")) {
		if (!delta)
			navigate(pageid(r->id));
		return NULL;
	}
	if (page == Main && !delta && value < 0 && !strcmp(r->action, "brightness")) {
		navigate(Brightness);
		return NULL;
	}
	if ((delta && r->percent < 0) || !strcmp(r->action, "info")
	    || (!delta && value < 0 && !strcmp(r->action, "brightness")))
		return NULL;
	char op[16];
	if (value >= 0)
		snprintf(op, sizeof op, "%d%%", value);
	else if (delta)
		snprintf(op, sizeof op, "5%%%c", delta > 0 ? '+' : '-');
	else
		strcpy(op, "toggle");
	if (preview) {
		printf("%s %s\n", r->action, op);
		fflush(stdout);
		return NULL;
	}
	if (!strcmp(r->action, "nmtui"))
		return r->action;
	/* Accumulate wheel steps while a previous command is still running. */
	if (queued && delta && !strcmp(pending.action, r->action)
	    && strchr(operation, '%') && operation[strlen(operation)-1] == op[2]) {
		int amount = atoi(operation) + 5;
		snprintf(operation, sizeof operation, "%d%%%c", MIN(100, amount), op[2]);
	} else if (!queued || (value >= 0 && !strcmp(pending.action, r->action))) {
		pending = *r;
		strcpy(operation, op);
		queued = 1;
	}
	return NULL;
}

/* Handle navigation before the page can consume the key or pointer event. */
static int
navigation(XEvent *ev)
{
	if (ev->type == KeyPress) {
		KeySym key = XLookupKeysym(&ev->xkey, 0);
		if (key == XK_Escape || (key == XK_Left && (ev->xkey.state & Mod1Mask)))
			return back() ? -1 : 1;
	}
	if (ev->type == ButtonPress) {
		int x = ev->xbutton.x, y = ev->xbutton.y;
		if (x < 0 || x >= ui.width || y < 0 || y >= ui.height)
			return -1;
		if (ev->xbutton.button == Button3 || ev->xbutton.button == 8)
			return back() ? -1 : 1;
		if (page != Calendar && ev->xbutton.button == Button1 && y >= ui.pad && y < ui.pad + ui.row
		    && x >= ui.pad && x < ui.pad + ui.cell && (depth || confirm || *query))
			return back() ? -1 : 1;
	}
	return 0;
}

static const char *
run(XIC ic)
{
	XEvent ev;
	KeySym key;
	Status status;
	wchar_t buf[32];
	const char *launch = NULL;

	for (;;) {
		int local = page == Calendar || page == Power || page == Search;
		if (fd < 0 && queued) {
			queued = failed = 0;
			start(&pending, operation);
			dirty = 1;
		} else if (!local && fd < 0 && now() >= refresh)
			start(NULL, NULL);
		int timeout = page == Calendar ? calendar_refresh() : -1;
		if (dirty) {
			if (page == Calendar)
				calendar_draw();
			else
				draw();
			dirty = 0;
		}
		if (!XPending(dpy)) {
			struct pollfd fds[] = { { ConnectionNumber(dpy), POLLIN, 0 }, { fd, POLLIN, 0 } };
			int delay = !local && fd < 0 ? (int)MAX(0, refresh - now()) : timeout;
			if (poll(fds, 2, delay) < 0) {
				if (errno == EINTR)
					continue;
				die("dwm-control: poll:");
			}
			if (fds[1].revents)
				receive();
			if (theme_changed)
				return NULL;
			if (fds[0].revents & (POLLERR | POLLHUP | POLLNVAL))
				return NULL;
			continue;
		}
		XNextEvent(dpy, &ev);
		if (XFilterEvent(&ev, None) || (ev.type != Expose && ev.type != KeyPress
		    && ev.type != ButtonPress && ev.type != MotionNotify))
			continue;
		int nav = navigation(&ev);
		if (nav < 0)
			return NULL;
		if (nav > 0) {
			dirty = 1;
			continue;
		}
		if (page == Calendar) {
			int result = calendar_event(&ev);
			if (result < 0 || (result && back()))
				return NULL;
			continue;
		}
		dirty = 1;
		if (ev.type == ButtonPress || ev.type == MotionNotify) {
			int click = ev.type == ButtonPress;
			int x = click ? ev.xbutton.x : ev.xmotion.x;
			int y = click ? ev.xbutton.y : ev.xmotion.y;
			int hit = popup_hit(&ui, x, y);
			if (click && page == Main && !depth && !*query && y < ui.pad + ui.row
			    && ev.xbutton.button == Button1) {
				navigate(Search);
				continue;
			}
			if (hit < 0 || first + hit >= total)
				continue;
			if (confirm && !click)
				continue;
			Item *r = &items[visible[first + hit]];
			int left = sliderleft(r), len = 3 * ui.cell;
			int center = ui.pad + (hit + 1) * ui.row + ui.row / 2;
			int track = left >= 0 && x >= left && x <= left + len
			         && abs(y - center) <= ui.row / 3;
			if (click && (ev.xbutton.button == Button4 || ev.xbutton.button == Button5)) {
				int d = ev.xbutton.button == Button4 ? 1 : -1;
				if (track) {
					selected = first + hit;
					activate(d, -1);
				} else
					move(-d);
				continue;
			}
			if (click && (ev.xbutton.button != Button1 || (confirm && now() - opened < 500)))
				continue;
			selected = first + hit;
			if (click)
				launch = activate(0, track ? (x - left) * 100 / len : -1);
		} else if (ev.type == KeyPress) {
			int n = XwcLookupString(ic, &ev.xkey, buf, LENGTH(buf), &key, &status);
			size_t len = wcslen(query);
			if (status == XBufferOverflow || status == XLookupNone)
				continue;
			if (status == XLookupChars)
				key = NoSymbol;
			switch (key) {
			case XK_Up: case XK_ISO_Left_Tab: move(-1); break;
			case XK_Tab: move(ev.xkey.state & ShiftMask ? -1 : 1); break;
			case XK_Down: move(1); break;
			case XK_Left:
				if (back())
					return NULL;
				break;
			case XK_Right:
				if (total && !confirm) {
					Item *r = &items[visible[selected]];
					if (!strcmp(r->action, "page") || (r->command && r->command->question)
					    || (page == Main && !strcmp(r->action, "brightness")))
						activate(0, -1);
				}
				break;
			case XK_plus: case XK_minus: case XK_KP_Add: case XK_KP_Subtract:
				if (!*query && total && items[visible[selected]].percent >= 0) {
					activate(key == XK_plus || key == XK_KP_Add ? 1 : -1, -1);
					break;
				}
				/* fall through */
			case XK_space:
				if (key == XK_space && !*query) {
					if (total && (!strcmp(items[visible[selected]].action, "volume")
					           || !strcmp(items[visible[selected]].action, "mic")))
						activate(0, -1);
					break;
				}
				/* fall through */
			default:
				if (confirm)
					break;
				if ((ev.xkey.state & ControlMask) && key == XK_u) {
					query[0] = 0;
					selected = first = 0;
					filter();
				} else if (n == 1 && iswprint(buf[0]) && len + 1 < LENGTH(query)) {
					query[len] = towlower(buf[0]);
					query[len + 1] = 0;
					selected = first = 0;
					filter();
				}
				break;
			case XK_BackSpace:
				if (len) {
					query[len - 1] = 0;
					selected = first = 0;
					filter();
				}
				break;
			case XK_Return: case XK_KP_Enter: launch = activate(0, -1); break;
			}
		}
		if (launch)
			return launch;
	}
}

static int
coordinate(const char *s)
{
	char *end;
	long n = strtol(s, &end, 10);
	if (s == end || *end || n < SHRT_MIN || n > SHRT_MAX)
		die("dwm-control: invalid anchor coordinate");
	return (int)n;
}

int
main(int argc, char **argv)
{
	setlocale(LC_CTYPE, "");
	if (argc == 4 && !strcmp(argv[1], "osd"))
		return osd(argv[2], argv[3]);
	ssize_t len = readlink("/proc/self/exe", backend, sizeof backend - 1);
	if (len < 0 || len >= (ssize_t)sizeof backend - 1)
		die("dwm-control: cannot locate executable");
	backend[len] = 0;
	char *base = strrchr(backend, '/');
	if (!base || sizeof backend - (size_t)(base - backend) < sizeof "/../lib/dwm/control.sh")
		die("dwm-control: invalid path");
	strcpy(base, "/../lib/dwm/control.sh");
	if (access(backend, X_OK))
		strcpy(base, "/control.sh");

	Point point;
	const Point *anchor = NULL;
	const char *name = strrchr(argv[0], '/');
	name = name ? name + 1 : argv[0];
	if (!strcmp(name, "dwm-calendar")) page = Calendar;
	if (!strcmp(name, "dwm-power")) page = Power;
	if (!strcmp(name, "dwm-palette")) page = Search;
	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "--preview"))
			preview = 1;
		else if (!strcmp(argv[i], "--anchor")) {
			if (i + 2 >= argc)
				die("dwm-control: --anchor requires X Y");
			point.x = coordinate(argv[++i]);
			point.y = coordinate(argv[++i]);
			anchor = &point;
		} else if (!strcmp(argv[i], "--help")) {
			printf("usage: dwm-control [--preview] [--anchor X Y] [page]\n"
			       "       dwm-control osd volume|brightness LEVEL\npages:");
			for (int j = 0; j < PageCount; j++)
				printf(" %s", pages[j].id);
			putchar('\n');
			return 0;
		} else if ((page = pageid(argv[i])) < 0)
			die("unknown page (see dwm-control --help)");
	}
	if (access(backend, X_OK) && page != Calendar && page != Power)
		die("dwm-control: control.sh not found");
	if (!(dpy = XOpenDisplay(NULL)))
		die("dwm-control: cannot open display");
	XSetLocaleModifiers("@im=none");
	XIM im = XOpenIM(dpy, NULL, NULL, NULL);
	if (!im)
		die("dwm-control: cannot open input method");
	popup_init(&ui, dpy, anchor);
	rows = MIN(maxrows, ui.available - 1);
	if (rows < 1)
		die("dwm-control: monitor too small");
	if (page == Calendar && (ui.available < CalendarRows || ui.span < CalendarCols * ui.cell + 2 * ui.pad))
		die("dwm-control: monitor too small for calendar");
	Anchor placement = anchor ? UiBlock : page == Power ? UiCenter :
	                   page == Search ? UiTop : UiRight;
	int cols = page == Calendar ? CalendarCols : page == Power ? 7 : columns;
	int lines = page == Calendar ? CalendarRows : page == Power ?
	            MIN(rows, (int)LENGTH(power)) + 1 : rows + 1;
	popup_open(&ui, "dwm-control", placement, cols, lines, ButtonPressMask | PointerMotionMask);
	enter(page, 0, L"");
	XIC ic = XCreateIC(im, XNInputStyle, XIMPreeditNothing | XIMStatusNothing,
	                  XNClientWindow, ui.win, XNFocusWindow, ui.win, NULL);
	if (!ic)
		die("dwm-control: cannot create input context");
	XSetICFocus(ic);
	const char *launch = run(ic);
	XDestroyIC(ic);
	XCloseIM(im);
	popup_free(&ui);
	XCloseDisplay(dpy);
	if (chosen) {
		if (preview) {
			puts(chosen->label);
			return 0;
		}
		execvp(chosen->argv[0], chosen->argv);
		die("dwm-control: cannot start %s:", chosen->argv[0]);
	}
	if (launch && !strcmp(launch, "nmtui"))
		execlp("st", "st", "-e", "nmtui", "connect", (char *)NULL);
	if (launch)
		die("dwm-control: cannot start %s", launch);
	return 0;
}
