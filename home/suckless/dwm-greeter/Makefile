# dwm-greeter - suckless greetd greeter using drw and feh
PREFIX ?= /usr/local

INCS = -I/usr/X11R6/include -I/usr/include/freetype2
LIBS = -L/usr/X11R6/lib -lX11 -lXft -lfontconfig

CPPFLAGS = -D_DEFAULT_SOURCE -D_BSD_SOURCE -D_XOPEN_SOURCE=700L
CFLAGS   = -std=c99 -Wall -Wextra -Os ${INCS} ${CPPFLAGS}
LDFLAGS  = ${LIBS}

all: dwm-greeter

.c.o:
	${CC} -c ${CFLAGS} $<

OBJ = dwm-greeter.o drw.o greetd.o session.o util.o

dwm-greeter: ${OBJ}
	${CC} -o $@ ${OBJ} ${LDFLAGS}

dwm-greeter.o: dwm-greeter.c drw.h greetd.h session.h util.h ../theme.h ../ui/metrics.h
greetd.o: greetd.c greetd.h
session.o: session.c session.h util.h
drw.o: drw.c drw.h util.h
util.o: util.c util.h

clean:
	rm -f dwm-greeter ${OBJ}

install: all
	mkdir -p ${DESTDIR}${PREFIX}/bin
	cp -f dwm-greeter dwm-xinit ${DESTDIR}${PREFIX}/bin
	chmod 755 ${DESTDIR}${PREFIX}/bin/dwm-greeter ${DESTDIR}${PREFIX}/bin/dwm-xinit
	rm -f ${DESTDIR}${PREFIX}/bin/dwm-greeter-bar

.PHONY: all clean install
