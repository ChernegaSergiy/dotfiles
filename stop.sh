#!/bin/sh
# stop.sh : end the :5 session
sudo pkill -u serhii; sleep 0.5; for p in $(pgrep -x Xvfb); do tr "\0" " " < /proc/$p/cmdline | grep -q "Xvfb :5 " && kill $p; done; sleep 0.5; rm -f /tmp/.X5-lock
