#!/bin/sh
# clock.sh 'YYYY-MM-DD HH:MM:SS' : make faked processes see that Kyiv time now.
# Only moves the clock forward: slstatus and dwm misbehave when time goes back.
# FORCE=1 allows a backward move (only before the session starts).
f=/tmp/fakesys/faketime
t=$(TZ=Europe/Kyiv date -d "$1" +%s); n=$(date +%s)
if [ -s $f ] && [ -z "$FORCE" ]; then
  cur=$((n + $(tr -d 's+' < $f)))
  if [ "$t" -lt "$cur" ]; then
    echo "clock.sh: $1 is behind the faked clock ($(TZ=Europe/Kyiv date -d @$cur +%T))" >&2
    exit 1
  fi
fi
printf '%+ds\n' $((t - n)) > $f
