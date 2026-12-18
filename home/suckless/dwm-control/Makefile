APP = dwm-control
MODULES = calendar.o
include ../ui/popup.mk

dwm-control.o: modules.h
calendar.o: calendar.c modules.h ../ui/drw.h ../ui/popup.h ../ui/util.h
	$(CC) -c $(CFLAGS) -o $@ calendar.c

install: install-helpers

install-helpers:
	mkdir -p ${DESTDIR}${PREFIX}/lib/dwm ${DESTDIR}${PREFIX}/bin
	install -m 755 control.sh ${DESTDIR}${PREFIX}/lib/dwm/control.sh
	for alias in dwm-calendar dwm-palette dwm-power; do \
		ln -sf dwm-control ${DESTDIR}${PREFIX}/bin/$$alias || exit 1; \
	done

.PHONY: install-helpers
