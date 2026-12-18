/* See LICENSE file for copyright and license details. */
static const int columns = 11;
static const int maxrows = 14;
static const int refresh_ms = 3000;

static const Module pages[PageCount] = {
	[Main]          = { "main", "Центр керування", "", "control settings налаштування" },
	[Audio]         = { "audio", "Звук", "", "volume mic devices гучність мікрофон пристрої" },
	[Brightness]    = { "brightness", "Яскравість", "", "backlight підсвітка" },
	[Wifi]          = { "wifi", "Wi-Fi", "", "network мережа інтернет" },
	[Bluetooth]     = { "bluetooth", "Bluetooth", "", "bt навушники" },
	[DisplayPage]   = { "display", "Монітори", "", "screen monitor екран дисплей" },
	[Battery]       = { "battery", "Батарея", "", "заряд акумулятор" },
	[Notifications] = { "notifications", "Сповіщення", "", "історія dunst history" },
	[Theme]         = { "theme", "Тема", "", "wallpaper шпалери фон" },
	[Calendar]      = { "calendar", "Календар", "", "today дата місяць" },
	[Power]         = { "power", "Живлення", "", "logout reboot shutdown suspend вихід сон вимкнення" },
	[Search]        = { "search", "Пошук команд…", "", "palette пошук" },
};

/* External actions are fixed argument lists. Search text never becomes a command. */
static const Command commands[] = {
	{ "", "Заблокувати екран", "Alt+Shift+X", "lock slock", NULL, { "/usr/local/bin/slock" } },
	{ "", "Знімок області", "Print", "screenshot area скріншот виділити", NULL, { "dwm-screenshot", "area" } },
	{ "", "Знімок усього екрана", "Shift+Print", "screenshot full скріншот", NULL, { "dwm-screenshot", "full" } },
	{ "", "Не турбувати", "", "notifications dnd сповіщення", NULL, { "dunstctl", "set-paused", "toggle" } },
	{ "", "Випадкові шпалери", "", "random wallpaper тема", NULL, { "dwm-wallpaper" } },
	{ "", "Перемкнути звук", "Mute", "volume audio mute", NULL, { "dwm-volume", "mute" } },
	{ "", "Перемкнути мікрофон", "", "microphone mic mute", NULL, { "wpctl", "set-mute", "@DEFAULT_AUDIO_SOURCE@", "toggle" } },
	{ "", "Відтворення / пауза", "Play", "music play pause музика", NULL, { "playerctl", "play-pause" } },
};

static const Command power[] = {
	{ "", "Заблокувати екран", "Alt+Shift+X", "lock slock", NULL, { "/usr/local/bin/slock" } },
	{ "", "Сон", "", "suspend", NULL, { "systemctl", "suspend" } },
	{ "", "Вихід", "›", "logout", "Завершити поточний сеанс?", { "loginctl", "terminate-session", "self" } },
	{ "", "Перезапуск", "›", "reboot", "Перезавантажити комп’ютер?", { "systemctl", "reboot" } },
	{ "", "Вимкнення", "›", "shutdown", "Вимкнути комп’ютер?", { "systemctl", "poweroff" } },
};
