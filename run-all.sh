#!/bin/sh
# run-all.sh : capture all README screenshots into /tmp/out in one session.
#
# Timeline (Kyiv time, Wed Dec 16 2026): Serhii logs in at 17:41 and goes
# through the scenes the way a person would, setting each one up by hand.
# The faked clock only moves forward; each scene sets its own network, CPU,
# RAM and battery figures for slstatus.
. "$(cd "$(dirname "$0")" && pwd)/lib.sh"
$D/stop.sh
rm -rf /tmp/out; mkdir -p /tmp/out
mkdir -p /tmp/fakesys && chmod 777 /tmp/fakesys
echo 0.40 > /tmp/fakesys/volume && chmod 666 /tmp/fakesys/volume

# fake battery, network, CPU and RAM for slstatus and dwm-greeter
if ! kill -0 "$(cat /tmp/fakesys/fakehw.pid 2>/dev/null)" 2>/dev/null; then
  python3 "$D/fakehw.py" >/tmp/fakehw.log 2>&1 &
  echo $! > /tmp/fakesys/fakehw.pid
fi

# 04: greeter
scene '{"rx":0,"tx":0,"cpu":2,"ram":1.1,"bat":67}'
FORCE=1 $D/clock.sh '2026-12-16 17:41:09'
sleep 1
$D/greeter.sh /tmp/out/04-greeter.png 2>/dev/null
echo "04-greeter at $(now)"

# log in
scene '{"rx":3100,"tx":820,"cpu":9,"ram":2.2,"bat":67}'
FORCE=1 $D/clock.sh '2026-12-16 17:41:37'
$D/session.sh
sleep 5
picom_stop

# 01: empty tag 2, wallpaper only
at 17:42:26
k alt+2
shot 01-wallpaper

# 00: three terminals on tag 1
scene '{"rx":421000,"tx":38900,"cpu":6,"ram":2.6,"bat":66}'
at 17:43:04
k alt+1
k alt+shift+Return; sleep 1.5
run 'cd ~/dotfiles' 0.6
k ctrl+l
at 17:44:12
k alt+shift+Return; sleep 1.5
run 'cd ~/dotfiles' 0.6
run 'git --no-pager log --oneline -11' 0.8
run 'ls home home/suckless' 0.6
at 17:45:21
k alt+shift+Return; sleep 1.5
run 'cd ~/dotfiles' 0.6
run 'head -n 40 home/suckless/dwm/config.h' 0.6
at 17:45:47
shot 00-desktop

# 03: volume key, then the launcher filtered to the session scripts
scene '{"rx":18400,"tx":4300,"cpu":5,"ram":2.6,"bat":66}'
at 17:46:52
picom_stop
settle
k alt+p; sleep 0.8
TD=120 t dwm
srun dwm-volume up
sleep 0.15
picom_start
import -window root /tmp/out/03-launcher.png
echo "03-launcher at $(now)"
k Escape

# 02: fastfetch in a floating terminal on tag 3
scene '{"rx":12170000,"tx":412000,"cpu":17,"ram":2.9,"bat":65}'
at 17:48:33
picom_stop
k alt+3
k alt+shift+Return; sleep 1.5
k alt+shift+space
w=$(xdotool getactivewindow); xdotool windowsize $w 1062 684; sleep 0.4; xdotool windowmove $w 152 190; sleep 0.6
run 'fastfetch' 1.5
at 17:49:02
shot 02-fastfetch

# 05: yazi on tag 4
scene '{"rx":312,"tx":96,"cpu":3,"ram":3.0,"bat":64}'
at 17:51:38
picom_stop
k alt+4
k alt+shift+Return; sleep 1.5
run 'yazi ~/.local/share/backgrounds' 2.5
k j; k j; k j
sleep 2
at 17:52:06
shot 05-yazi

# 06: zathura and feh on tag 5, started from a terminal that is then closed
scene '{"rx":1950,"tx":12600,"cpu":5,"ram":3.2,"bat":63}'
at 17:54:41
picom_stop
k alt+5
k alt+shift+Return; sleep 1.5
run 'groff -man -Tpdf ~/suckless/dwm/dwm.1 > /tmp/dwm-manual.pdf' 1
run 'setsid -f feh -. -B black ~/.local/share/backgrounds/pastel-indigo.png; sleep 1; setsid -f zathura /tmp/dwm-manual.pdf; exit' 3.5
at 17:55:13
shot 06-zathura

# 07: Firefox on tag 9
scene '{"rx":1790000,"tx":47100,"cpu":24,"ram":4.4,"bat":62}'
at 17:58:24
picom_stop
k alt+9
NOFAKE=1 srun firefox --profile /home/serhii/.mozilla/firefox/serhii.default-release https://dwm.suckless.org/
sleep 14
at 17:58:51
shot 07-firefox
