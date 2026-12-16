# lib.sh : helpers for driving the :5 session; source it
D=$(cd "$(dirname "$0")" && pwd)
H=/opt/screenshot-harness
FT="LD_PRELOAD=/usr/lib/x86_64-linux-gnu/faketime/libfaketime.so.1 FAKETIME_TIMESTAMP_FILE=/tmp/fakesys/faketime FAKETIME_NO_CACHE=1"
export DISPLAY=:5

k() { xdotool key --delay 60 "$@"; sleep 0.4; }
t() { xdotool type --delay "${TD:-45}" -- "$1"; sleep 0.2; }
run() { t "$1"; xdotool key Return; sleep "${2:-1}"; }
at() { $D/clock.sh "2026-12-16 $1"; }
scene() { echo "$1" > /tmp/fakesys/scene.json; }
now() { env $FT TZ=Europe/Kyiv date "+${1:-%T}"; }

# picom's glx backend draws only its first frame on Xvfb, so restart it with
# the real config (vsync off, which Xvfb cannot do anyway) right before a capture
picom_stop() { sudo pkill -x picom; while pgrep -x picom >/dev/null; do sleep 0.05; done; }
picom_start() {
  sudo -u serhii env DISPLAY=:5 setsid picom --config $H/picom.conf >/tmp/picom.log 2>&1 </dev/null &
  sleep 0.8
}

# wait until slstatus shows the faked minute without n/a, so it has read the
# current scene for two intervals
settle() {
  want=$(now %H:%M)
  for i in $(seq 30); do
    s=$(xprop -root WM_NAME)
    case "$s" in *n/a*) ;; *"$want"*) break ;; esac
    sleep 0.5
  done
  sleep 2.2
}
shot() { settle; picom_stop; picom_start; import -window root "/tmp/out/$1.png"; echo "$1 at $(now)"; }

# srun CMD... : run as serhii in the session environment (as if from dmenu)
srun() {
  pid=$(pgrep -u serhii -x dwm)
  { sudo cat /proc/$pid/environ | grep -zv -e '^PWD=' ${NOFAKE:+-e '^LD_PRELOAD='}
    printf '%s\0' sh -c 'cd && exec "$@"' sh "$@"; } |
    (cd /tmp && sudo xargs -0 sudo -u serhii env -i) >/tmp/srun.log 2>&1 &
}
