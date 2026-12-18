APP = dwm-control
include ../ui/popup.mk

install: install-backend

install-backend:
	mkdir -p ${DESTDIR}${PREFIX}/lib/dwm
	install -m 755 control.sh ${DESTDIR}${PREFIX}/lib/dwm/control.sh

.PHONY: install-backend
