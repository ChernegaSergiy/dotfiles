/* See LICENSE file for copyright and license details. */
enum { UiNormal, UiSelected, UiAccent, UiBorder, UiSchemeCount };
typedef enum { UiTop, UiRight, UiCenter, UiBlock, UiBottom } Anchor;
typedef struct { int x, y; } Point;
typedef struct {
	Drw *drw;
	Window win;
	Clr *scheme[UiSchemeCount];
	int origin, span, x, y, available, width, height, row, pad, cell;
	int monitor_y, monitor_h;
} Popup;

void popup_init(Popup *p, Display *dpy, const Point *point);
void popup_open(Popup *p, char *name, Anchor anchor, int cols, int rows, unsigned int events);
void popup_begin(Popup *p, int rows);
void popup_end(Popup *p);
void popup_free(Popup *p);
void popup_text(Popup *p, int style, int x, int y, int w, const char *s, int center);
void popup_item(Popup *p, int index, int active, const char *icon, const char *label, const char *hint);
int popup_hit(Popup *p, int x, int y);
