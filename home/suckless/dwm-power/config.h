/* See LICENSE file for copyright and license details. */
static const char *fonts[] = { "JetBrains Mono:size=10", "monospace:size=10" };
static const char *icons[] = { "Symbols Nerd Font:size=23" };

static const Action actions[] = {
	{ "", "Блокування", NULL, { "/usr/local/bin/slock" } },
	{ "", "Сон", NULL, { "systemctl", "suspend" } },
	{ "", "Вихід", "Завершити поточний сеанс?", { "loginctl", "terminate-session", "self" } },
	{ "", "Перезапуск", "Перезавантажити комп’ютер?", { "systemctl", "reboot" } },
	{ "", "Вимкнення", "Вимкнути комп’ютер?", { "systemctl", "poweroff" } },
};
