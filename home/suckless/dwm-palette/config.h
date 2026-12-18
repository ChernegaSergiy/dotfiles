/* See LICENSE file for copyright and license details. */
static const int maxrows = 10;

/* Icon, command label, shortcut, search aliases, executable and arguments. */
static const Command commands[] = {
	{ "", "Центр керування", "", "dwm-control settings налаштування панель", { "dwm-control" } },
	{ "", "Термінал", "Alt+Shift+Enter", "terminal shell st відкрити нове вікно", { "st" } },
	{ "", "Файли · Yazi", "", "files explorer менеджер відкрити", { "st", "-e", "yazi" } },
	{ "", "Браузер · Firefox", "", "browser web інтернет відкрити", { "firefox" } },
	{ "", "Календар", "", "dwm-calendar дата показати поточний місяць", { "dwm-calendar" } },
	{ "", "Знімок області", "Print", "screenshot area скріншот виділення області екрана виділити область", { "dwm-screenshot", "area" } },
	{ "", "Знімок усього екрана", "Shift+Print", "screenshot full скріншот захопити весь", { "dwm-screenshot", "full" } },
	{ "", "Режим «Не турбувати»", "", "notifications toggle dunst dnd сповіщення перемкнути", { "dunstctl", "set-paused", "toggle" } },
	{ "", "Випадкові шпалери", "", "wallpaper random theme фон тема робочий стіл", { "dwm-wallpaper" } },
	{ "", "Перемкнути звук", "Mute", "volume audio mute гучність динаміків", { "dwm-volume", "mute" } },
	{ "", "Перемкнути мікрофон", "", "microphone mic mute pipewire звук", { "wpctl", "set-mute", "@DEFAULT_AUDIO_SOURCE@", "toggle" } },
	{ "", "Відтворення / пауза", "Play", "music media play pause музика або", { "playerctl", "play-pause" } },
	{ "", "Заблокувати екран", "Alt+Shift+X", "lock screen slock сеанс", { "/usr/local/bin/slock" } },
	{ "", "Меню живлення", "", "dwm-power logout reboot shutdown suspend вихід сон вимкнення сеанс відкрити", { "dwm-power" } },
};
