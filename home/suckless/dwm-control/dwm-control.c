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
#include "config.h"

typedef struct {
	char action[24], id[256], icon[16], label[512], hint[256];
	int percent;
} Item;

static const struct { const char *id, *title; } pages[] = {
	{ "main", "Керування" }, { "audio", "Звук" }, { "wifi", "Wi-Fi" },
	{ "bluetooth", "Bluetooth" }, { "theme", "Тема" },
};
static Display *dpy;
static Popup ui;
static Item items[128];
static int visible[LENGTH(items)], count, total, rows, first, selected, page, previous, preview;
static wchar_t query[64];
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
	wchar_t key[1024];
	total = 0;
	for (int i = 0; i < count; i++) {
		Item *r = &items[i];
		if (*query) {
			int n = swprintf(key, LENGTH(key), L"%s %s %s %s", r->label, r->hint, r->action, r->id);
			if (n < 0)
				continue;
			for (int j = 0; j < n; j++)
				key[j] = towlower(key[j]);
			if (!wcsstr(key, query))
				continue;
		}
		visible[total++] = i;
	}
	selected = MAX(0, MIN(selected, total - 1));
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
	int w = drw_fontset_getwidth(ui.drw, hint);
	int end = ui.width - 2 * ui.pad;
	popup_begin(&ui, n + 1);
	if (*query)
		snprintf(title, sizeof title, "%ls", query);
	else
		snprintf(title, sizeof title, "%s", pages[page].title);
	popup_text(&ui, UiAccent, ui.pad, ui.pad, ui.cell, page ? "‹" : "", 1);
	popup_text(&ui, UiNormal, ui.pad + ui.cell, ui.pad, end - ui.cell - 2 * ui.pad - w, title, 0);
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
	popup_end(&ui);
}

static void
navigate(int next)
{
	if (next < 0)
		return;
	if (!page)
		previous = total ? visible[selected] : 0;
	page = next;
	selected = first = total = count = failed = 0;
	query[0] = 0;
	refresh = 0;
	if (!page)
		selected = previous;
}

static int
back(void)
{
	if (*query) {
		query[0] = 0;
		selected = first = 0;
		filter();
	} else if (page)
		navigate(0);
	else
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
	if (!strcmp(r->action, "page")) {
		if (!delta)
			navigate(pageid(r->id));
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
	if (!strcmp(r->action, "power") || !strcmp(r->action, "lock") || !strcmp(r->action, "nmtui"))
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

static const char *
run(XIC ic)
{
	XEvent ev;
	KeySym key;
	Status status;
	wchar_t buf[32];
	const char *launch = NULL;

	for (;;) {
		if (fd < 0 && queued) {
			queued = failed = 0;
			start(&pending, operation);
			dirty = 1;
		} else if (fd < 0 && now() >= refresh)
			start(NULL, NULL);
		if (dirty) {
			draw();
			dirty = 0;
		}
		if (!XPending(dpy)) {
			struct pollfd fds[] = { { ConnectionNumber(dpy), POLLIN, 0 }, { fd, POLLIN, 0 } };
			int delay = fd < 0 ? (int)MAX(0, refresh - now()) : -1;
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
		dirty = 1;
		if (ev.type == ButtonPress || ev.type == MotionNotify) {
			int click = ev.type == ButtonPress;
			int x = click ? ev.xbutton.x : ev.xmotion.x;
			int y = click ? ev.xbutton.y : ev.xmotion.y;
			int hit = popup_hit(&ui, x, y);
			if (click && (x < 0 || x >= ui.width || y < 0 || y >= ui.height))
				return NULL;
			if (click && page && y < ui.pad + ui.row && ev.xbutton.button == Button1) {
				back();
				continue;
			}
			if (hit < 0 || first + hit >= total)
				continue;
			selected = first + hit;
			if (click && ev.xbutton.button == Button1) {
				Item *r = &items[visible[selected]];
				int left = sliderleft(r);
				int len = 3 * ui.cell;
				int value = -1;
				if (left >= 0 && x >= left && x <= left + len)
					value = (x - left) * 100 / len;
				launch = activate(0, value);
			}
			if (click && (ev.xbutton.button == Button4 || ev.xbutton.button == Button5)) {
				int d = ev.xbutton.button == Button4 ? 1 : -1;
				if (items[visible[selected]].percent >= 0)
					activate(d, -1);
				else
					move(-d);
			}
		} else if (ev.type == KeyPress) {
			int n = XwcLookupString(ic, &ev.xkey, buf, LENGTH(buf), &key, &status);
			size_t len = wcslen(query);
			if (status == XBufferOverflow || status == XLookupNone)
				continue;
			if (status == XLookupChars)
				key = NoSymbol;
			switch (key) {
			case XK_Escape:
				if (back())
					return NULL;
				break;
			case XK_Up: case XK_ISO_Left_Tab: move(-1); break;
			case XK_Tab: case XK_Down: move(1); break;
			case XK_Left: case XK_Right:
				if (total && items[visible[selected]].percent >= 0)
					activate(key == XK_Right ? 1 : -1, -1);
				else if (key == XK_Left && page)
					back();
				else if (key == XK_Right && total && !strcmp(items[visible[selected]].action, "page"))
					activate(0, -1);
				break;
			case XK_space:
				if (!*query) {
					launch = activate(0, -1);
					break;
				}
				/* fall through */
			default:
				if (n == 1 && iswprint(buf[0]) && len + 1 < LENGTH(query)) {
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

int
main(int argc, char **argv)
{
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
	if (access(backend, X_OK))
		die("dwm-control: control.sh not found");
	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "--preview"))
			preview = 1;
		else if ((page = pageid(argv[i])) < 0)
			die("usage: dwm-control [--preview] [main|audio|wifi|bluetooth|theme]");
	}
	setlocale(LC_CTYPE, "");
	if (!(dpy = XOpenDisplay(NULL)))
		die("dwm-control: cannot open display");
	XSetLocaleModifiers("@im=none");
	XIM im = XOpenIM(dpy, NULL, NULL, NULL);
	if (!im)
		die("dwm-control: cannot open input method");
	popup_init(&ui, dpy);
	rows = MIN(maxrows, ui.available - 1);
	if (rows < 1)
		die("dwm-control: monitor too small");
	popup_open(&ui, "dwm-control", UiRight, columns, rows + 1, ButtonPressMask | PointerMotionMask);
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
	if (launch && !strcmp(launch, "lock"))
		execl("/usr/local/bin/slock", "slock", (char *)NULL);
	if (launch && !strcmp(launch, "power"))
		execlp("dwm-power", "dwm-power", (char *)NULL);
	if (launch && !strcmp(launch, "nmtui"))
		execlp("st", "st", "-e", "nmtui", "connect", (char *)NULL);
	if (launch)
		die("dwm-control: cannot start %s", launch);
	return 0;
}
