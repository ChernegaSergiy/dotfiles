/* See LICENSE file for copyright and license details. */
typedef struct { int x, y, w, h; } MonitorRect;

MonitorRect popup_monitor(Display *dpy);
Window popup_open(Display *dpy, char *name, int x, int y, int w, int h,
                  unsigned long bg, unsigned long border, unsigned int buttons);
