.POSIX:

PREFIX ?= /usr/local
PKG_CONFIG ?= pkg-config

GIOFLAGS := $(shell $(PKG_CONFIG) --cflags gio-2.0)
GIOLIBS := $(shell $(PKG_CONFIG) --libs gio-2.0)
FM1CFLAGS = -O2 -Wall -Wextra -Wno-unused-parameter $(GIOFLAGS) $(CFLAGS)

all: yazi-fm1

yazi-fm1: yazi-fm1.c
	$(CC) $(FM1CFLAGS) -o $@ yazi-fm1.c $(LDFLAGS) $(GIOLIBS)

clean:
	rm -f yazi-fm1

install: yazi-fm1
	mkdir -p $(DESTDIR)$(PREFIX)/bin
	install -m 755 yazi-fm1 $(DESTDIR)$(PREFIX)/bin/yazi-fm1.new
	mv -f $(DESTDIR)$(PREFIX)/bin/yazi-fm1.new $(DESTDIR)$(PREFIX)/bin/yazi-fm1

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/yazi-fm1

.PHONY: all clean install uninstall
