/*
 * dwm-calendar - a month calendar that drops down from the dwm bar.
 *
 * Left/h and Right/l (or the scroll wheel) change the month, Up/k and Down/j
 * the year, Home/t returns to today. Escape, q or a click outside closes it.
 *
 * See LICENSE file for copyright and license details.
 */
#include <limits.h>
#include <stdio.h>
#include <time.h>

#include <X11/Xlib.h>
#include <X11/Xft/Xft.h>
#include <X11/keysym.h>

#include "drw.h"
#include "util.h"
#include "popup.h"
#include "modules.h"

static const char *months[] = {
	"Січень", "Лютий", "Березень", "Квітень", "Травень", "Червень",
	"Липень", "Серпень", "Вересень", "Жовтень", "Листопад", "Грудень",
};

/* the week starts on Monday; the last two are the weekend */
static const char *weekdays[] = { "Пн", "Вт", "Ср", "Чт", "Пт", "Сб", "Нд" };

#define COLS CalendarCols
#define ROWS CalendarRows

static Popup *ui;
static int cellw, rowh, pad, left, nested;
static int year, month;          /* shown, month is 0..11 */
static struct tm today;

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
	popup_text(ui, s, x, y, w, text, 1);
}

void
calendar_draw(void)
{
	char buf[64];
	int i, d, pos, n, s;

	popup_begin(ui, ROWS);
	if (nested)
		cell(pad, pad, cellw, "←", UiAccent);
	cell(left, pad, cellw, "‹", UiAccent);
	snprintf(buf, sizeof buf, "%s %d", months[month], year);
	cell(left + cellw, pad, (COLS - 2) * cellw, buf, UiNormal);
	cell(left + (COLS - 1) * cellw, pad, cellw, "›", UiAccent);

	for (i = 0; i < COLS; i++)
		cell(left + i * cellw, pad + rowh, cellw, weekdays[i],
		     i >= 5 ? UiAccent : UiNormal);

	pos = firstweekday(year, month);
	n = daysinmonth(year, month);
	for (d = 1; d <= n; d++, pos++) {
		s = UiNormal;
		if (d == today.tm_mday && month == today.tm_mon
		    && year == today.tm_year + 1900)
			s = UiSelected;
		snprintf(buf, sizeof buf, "%d", d);
		cell(left + pos % COLS * cellw, pad + (2 + pos / COLS) * rowh,
		     cellw, buf, s);
	}
	popup_end(ui);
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
	calendar_draw();
}

static void
showtoday(void)
{
	year = today.tm_year + 1900;
	month = today.tm_mon;
	calendar_draw();
}

void
calendar_init(Popup *popup, int child)
{
	nested = child && popup->width >= (COLS + 2) * popup->cell + 2 * popup->pad;
	ui = popup;
	cellw = ui->cell;
	rowh = ui->row;
	pad = ui->pad;
	left = (ui->width - COLS * cellw) / 2;
	time_t now = time(NULL);
	if (now == (time_t)-1 || !localtime_r(&now, &today))
		die("dwm-control: cannot determine the local date");
	year = today.tm_year + 1900;
	month = today.tm_mon;
}

/* Refresh today before handling input, even if the clock changed while idle.
 * Return the poll timeout in milliseconds, retrying clock errors in a minute. */
int
calendar_refresh(void)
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
		calendar_draw();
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

/* Global navigation and outside clicks are handled by dwm-control. */
int
calendar_event(XEvent *ev)
{
	if (ev->type == Expose && !ev->xexpose.count)
		calendar_draw();
	if (ev->type == KeyPress) {
		switch (XLookupKeysym(&ev->xkey, 0)) {
		case XK_q: return 1;
		case XK_Left: case XK_h: shift(-1); break;
		case XK_Right: case XK_l: shift(1); break;
		case XK_Up: case XK_k: shift(-12); break;
		case XK_Down: case XK_j: shift(12); break;
		case XK_Home: case XK_t: showtoday(); break;
		}
	}
	if (ev->type == ButtonPress) {
		int x = ev->xbutton.x, y = ev->xbutton.y;
		if (ev->xbutton.button == Button4)
			shift(-1);
		else if (ev->xbutton.button == Button5)
			shift(1);
		else if (ev->xbutton.button == Button1 && y >= pad && y < pad + rowh) {
			if (nested && x >= pad && x < pad + cellw)
				return 1;
			if (x >= left && x < left + cellw)
				shift(-1);
			else if (x >= left + (COLS - 1) * cellw && x < left + COLS * cellw)
				shift(1);
			else if (x >= left && x < left + COLS * cellw)
				showtoday();
		}
	}
	return 0;
}
