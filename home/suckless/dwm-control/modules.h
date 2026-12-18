/* See LICENSE file for copyright and license details. */
enum Page {
	Main, Audio, Brightness, Wifi, Bluetooth, DisplayPage, Battery,
	Notifications, Theme, Calendar, Power, Search, PageCount
};

typedef struct {
	const char *id, *title, *icon, *keywords;
} Module;

typedef struct {
	const char *icon, *label, *hint, *keywords, *question;
	char *argv[6];
} Command;

enum { CalendarRows = 8, CalendarCols = 7 };
void calendar_init(Popup *popup, int child);
int calendar_refresh(void);
void calendar_draw(void);
int calendar_event(XEvent *ev);
int osd(const char *kind, const char *level);
