# dwm-greeter - suckless greetd greeter using dmenu, feh, and slstatus
PREFIX ?= /usr/local

INCS = -I/usr/X11R6/include -I/usr/include/freetype2
LIBS = -L/usr/X11R6/lib -lX11 -lXft -lfontconfig

CPPFLAGS = -D_DEFAULT_SOURCE -D_BSD_SOURCE -D_XOPEN_SOURCE=700L
CFLAGS   = -std=c99 -Wall -Wextra -Os ${INCS} ${CPPFLAGS}
LDFLAGS  = ${LIBS}

all: dwm-greeter dwm-greeter-bar

.c.o:
	${CC} -c ${CFLAGS} $<

dwm-greeter: dwm-greeter.o
	${CC} -o $@ dwm-greeter.o

dwm-greeter-bar: dwm-greeter-bar.o drw.o util.o
	${CC} -o $@ dwm-greeter-bar.o drw.o util.o ${LDFLAGS}

dwm-greeter-bar.o: dwm-greeter-bar.c drw.h util.h
dwm-greeter.o: dwm-greeter.c
drw.o: drw.c drw.h util.h
util.o: util.c util.h

clean:
	rm -f dwm-greeter dwm-greeter-bar dwm-greeter.o dwm-greeter-bar.o drw.o util.o

install: all
	mkdir -p ${DESTDIR}${PREFIX}/bin
	cp -f dwm-greeter dwm-greeter-bar dwm-xinit ${DESTDIR}${PREFIX}/bin
	chmod 755 ${DESTDIR}${PREFIX}/bin/dwm-greeter ${DESTDIR}${PREFIX}/bin/dwm-greeter-bar ${DESTDIR}${PREFIX}/bin/dwm-xinit

.PHONY: all clean install
