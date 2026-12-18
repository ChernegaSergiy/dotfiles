/* See LICENSE file for copyright and license details. */
static const Action actions[] = {
	{ "", "Блокування", NULL, { "/usr/local/bin/slock" } },
	{ "", "Сон", NULL, { "systemctl", "suspend" } },
	{ "", "Вихід", "Завершити поточний сеанс?", { "loginctl", "terminate-session", "self" } },
	{ "", "Перезапуск", "Перезавантажити комп’ютер?", { "systemctl", "reboot" } },
	{ "", "Вимкнення", "Вимкнути комп’ютер?", { "systemctl", "poweroff" } },
};
