# dwm-calendar - month calendar using drw
PREFIX ?= /usr/local

INCS = -I/usr/X11R6/include -I/usr/include/freetype2
LIBS = -L/usr/X11R6/lib -lX11 -lXinerama -lXft -lfontconfig

CPPFLAGS = -D_DEFAULT_SOURCE -D_BSD_SOURCE -D_XOPEN_SOURCE=700L
CFLAGS   = -std=c99 -Wall -Wextra -Os ${INCS} ${CPPFLAGS}
LDFLAGS  = ${LIBS}

OBJ = dwm-calendar.o drw.o util.o

all: dwm-calendar

.c.o:
	${CC} -c ${CFLAGS} $<

dwm-calendar: ${OBJ}
	${CC} -o $@ ${OBJ} ${LDFLAGS}

dwm-calendar.o: dwm-calendar.c config.h drw.h util.h ../theme.h
drw.o: drw.c drw.h util.h
util.o: util.c util.h

clean:
	rm -f dwm-calendar ${OBJ}

install: all
	mkdir -p ${DESTDIR}${PREFIX}/bin
	cp -f dwm-calendar ${DESTDIR}${PREFIX}/bin
	chmod 755 ${DESTDIR}${PREFIX}/bin/dwm-calendar

.PHONY: all clean install
