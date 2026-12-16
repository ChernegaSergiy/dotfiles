#!/bin/sh
# greeter.sh OUT.png : dwm-greeter on fedora as greetd shows it, at the faked time
D=$(cd "$(dirname "$0")" && pwd)
H=/opt/screenshot-harness
Xvfb :6 -screen 0 1920x1080x24 -ac -noreset -nolisten tcp >/tmp/xvfb6.log 2>&1 & xp=$!
sleep 1
printf 'user=serhii\nsession=dwm\ntheme=pastel-indigo\n' > /tmp/dwm-greeter-state
sudo unshare --uts sh -c 'hostname fedora; exec env DISPLAY=:6 TZ=Europe/Kyiv LANG=en_US.UTF-8 HOME=/home/serhii \
  LD_PRELOAD=/usr/lib/x86_64-linux-gnu/faketime/libfaketime.so.1 \
  FAKETIME_TIMESTAMP_FILE=/tmp/fakesys/faketime FAKETIME_NO_CACHE=1 \
  sh -c "feh --no-fehbg --bg-fill /home/serhii/.local/share/backgrounds/pastel-indigo.png; setxkbmap -layout us,ua -option grp:win_space_toggle; exec '"$H"'/dwm-greeter --preview"' >/tmp/greeter.log 2>&1 &
sleep 2.5
DISPLAY=:6 import -window root "$1"
kill $xp
