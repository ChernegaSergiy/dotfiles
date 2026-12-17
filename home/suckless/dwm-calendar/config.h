/* See LICENSE file for copyright and license details. */

/* keep the font equal to dwm's, so the calendar sits right below the bar */
static const char *fonts[] = {
	"JetBrains Mono:size=10",
	"Symbols Nerd Font:size=10",
	"monospace:size=10",
};

/* used when neither _DWM_PALETTE nor the DWM_* variables are set */
static const char *defaultcolors[] = {
	[ColorBg]       = "#192039",
	[ColorFg]       = "#d8d5df",
	[ColorBorder]   = "#393444",
	[ColorAccent]   = "#9badff",
	[ColorOnAccent] = "#11182e",
};

static const char *months[] = {
	"Січень", "Лютий", "Березень", "Квітень", "Травень", "Червень",
	"Липень", "Серпень", "Вересень", "Жовтень", "Листопад", "Грудень",
};

/* the week starts on Monday; the last two are the weekend */
static const char *weekdays[] = { "Пн", "Вт", "Ср", "Чт", "Пт", "Сб", "Нд" };
