#!/bin/sh
# session.sh : start Xvfb :5 and the real dwm-start session as serhii@fedora,
# with faked time (clock.sh) and faked hardware (fakehw.py)
D=$(cd "$(dirname "$0")" && pwd)
H=/opt/screenshot-harness
Xvfb :5 -screen 0 1920x1080x24 +extension GLX +extension Composite -ac -noreset -nolisten tcp >/tmp/xvfb5.log 2>&1 &
sleep 1
sudo unshare --uts --mount sh -c 'mount --bind '"$H"'/os-release /usr/lib/os-release; mount --bind '"$H"'/localbin /usr/local/bin; hostname fedora; exec sudo -u serhii -H env -i \
  HOME=/home/serhii USER=serhii LOGNAME=serhii SHELL=/usr/bin/zsh \
  DISPLAY=:5 TZ=Europe/Kyiv LANG=en_US.UTF-8 \
  PATH='"$H"'/fakebin:/usr/local/bin:/usr/bin:/bin \
  LD_PRELOAD=/usr/lib/x86_64-linux-gnu/faketime/libfaketime.so.1 \
  FAKETIME_TIMESTAMP_FILE=/tmp/fakesys/faketime FAKETIME_NO_CACHE=1 FAKETIME_SKIP_CMDS=picom \
  /bin/sh -c "cd /home/serhii && exec dbus-run-session -- /home/serhii/.local/bin/dwm-start"' >/tmp/session.log 2>&1 &
