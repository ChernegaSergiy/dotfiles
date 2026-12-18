PREFIX ?= /usr/local

INCS = -I../ui -I/usr/X11R6/include -I/usr/include/freetype2
LIBS = -L/usr/X11R6/lib -lX11 -lXinerama -lXft -lfontconfig

CPPFLAGS = -D_DEFAULT_SOURCE -D_BSD_SOURCE -D_XOPEN_SOURCE=700L
CFLAGS   = -std=c99 -Wall -Wextra -Os ${INCS} ${CPPFLAGS}
LDFLAGS  = ${LIBS}

OBJ = $(APP).o drw.o util.o popup.o

all: $(APP)

$(APP): $(OBJ)
	$(CC) -o $@ $(OBJ) $(LDFLAGS)

$(APP).o: $(APP).c config.h ../ui/drw.h ../ui/util.h ../ui/popup.h ../theme.h
	$(CC) -c $(CFLAGS) -o $@ $(APP).c

drw.o: ../ui/drw.c ../ui/drw.h ../ui/util.h
	$(CC) -c $(CFLAGS) -o $@ ../ui/drw.c

util.o: ../ui/util.c ../ui/util.h
	$(CC) -c $(CFLAGS) -o $@ ../ui/util.c

popup.o: ../ui/popup.c ../ui/popup.h ../ui/util.h ../ui/drw.h ../ui/metrics.h ../theme.h
	$(CC) -c $(CFLAGS) -o $@ ../ui/popup.c

clean:
	rm -f $(APP) ${OBJ}

install: all
	mkdir -p ${DESTDIR}${PREFIX}/bin
	cp -f $(APP) ${DESTDIR}${PREFIX}/bin
	chmod 755 ${DESTDIR}${PREFIX}/bin/$(APP)

.PHONY: all clean install
