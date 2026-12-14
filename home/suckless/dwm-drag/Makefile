.POSIX:

PREFIX ?= /usr/local
PKG_CONFIG ?= pkg-config

GTKFLAGS := $(shell $(PKG_CONFIG) --cflags gtk4)
GTKLIBS := $(shell $(PKG_CONFIG) --libs gtk4)
DRAGCFLAGS = -O2 -Wall -Wextra -Wno-unused-parameter -Wno-deprecated-declarations $(GTKFLAGS) $(CFLAGS)

all: dwm-drag

dwm-drag: dwm-drag.c
	$(CC) $(DRAGCFLAGS) -o $@ dwm-drag.c $(LDFLAGS) $(GTKLIBS)

clean:
	rm -f dwm-drag

install: dwm-drag
	mkdir -p $(DESTDIR)$(PREFIX)/bin
	install -m 755 dwm-drag $(DESTDIR)$(PREFIX)/bin/dwm-drag.new
	mv -f $(DESTDIR)$(PREFIX)/bin/dwm-drag.new $(DESTDIR)$(PREFIX)/bin/dwm-drag

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/dwm-drag

.PHONY: all clean install uninstall
