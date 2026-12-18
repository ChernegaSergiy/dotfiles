/* See LICENSE file for copyright and license details. */
static const char *fonts[] = {
	"Noto Sans:pixelsize=13", "Symbols Nerd Font:pixelsize=14", "sans-serif:pixelsize=13"
};
static const int maxrows = 10;

/* Icon, command label, shortcut, search aliases, executable and arguments. */
static const Command commands[] = {
	{ "", "Термінал: Відкрити нове вікно", "Alt Shift Enter", "terminal shell st", { "st" } },
	{ "", "Файли: Відкрити Yazi", "", "files explorer менеджер", { "st", "-e", "yazi" } },
	{ "", "Браузер: Відкрити Firefox", "", "browser web інтернет", { "firefox" } },
	{ "", "Календар: Показати поточний місяць", "", "dwm-calendar дата", { "dwm-calendar" } },
	{ "", "Знімок екрана: Виділити область", "Print", "screenshot area скріншот виділення області", { "dwm-screenshot", "area" } },
	{ "", "Знімок екрана: Захопити весь екран", "Shift Print", "screenshot full скріншот", { "dwm-screenshot", "full" } },
	{ "", "Сповіщення: Перемкнути «Не турбувати»", "", "notifications toggle dunst dnd", { "dunstctl", "set-paused", "toggle" } },
	{ "", "Робочий стіл: Випадкові шпалери", "", "wallpaper random theme фон тема", { "dwm-wallpaper" } },
	{ "", "Звук: Перемкнути звук динаміків", "Mute", "volume audio mute гучність", { "dwm-volume", "mute" } },
	{ "", "Звук: Перемкнути мікрофон", "", "microphone mic mute pipewire", { "wpctl", "set-mute", "@DEFAULT_AUDIO_SOURCE@", "toggle" } },
	{ "", "Музика: Відтворення або пауза", "Play", "music media play pause", { "playerctl", "play-pause" } },
	{ "", "Сеанс: Заблокувати екран", "Alt Shift X", "lock screen slock", { "/usr/local/bin/slock" } },
	{ "", "Сеанс: Відкрити меню живлення", "", "dwm-power logout reboot shutdown suspend вихід сон вимкнення", { "dwm-power" } },
};
