# shellcheck shell=sh
#
# theme.sh - find and load the session palette.
#
# Sourced with "." by dwm-start, dwm-wallpaper and dwm-askpass, so that the
# colors land in the environment of the calling shell.
#
# A theme is NAME.png plus NAME.theme in ~/.local/share/backgrounds.

# the variables below are used by the scripts that source this file
# shellcheck disable=SC2034
# theme files and the name of the current theme
theme_dir="$HOME/.local/share/backgrounds"
theme_current_file="${XDG_CACHE_HOME:-$HOME/.cache}/dwm-wallpaper"

# colors that dwm, st, dmenu and D-Bus activated programs read.
# ST_0..ST_15 are the terminal ANSI palette from the theme file.
# shellcheck disable=SC2034
theme_vars="DWM_BG DWM_FG DWM_BORDER DWM_ACCENT DWM_ON_ACCENT DWM_ST_BG DWM_ST_FG \
ST_0 ST_1 ST_2 ST_3 ST_4 ST_5 ST_6 ST_7 \
ST_8 ST_9 ST_10 ST_11 ST_12 ST_13 ST_14 ST_15"

# Export the colors of theme $1. Fails if its palette cannot be read or
# parsed.
theme_load() {
    [ -r "$theme_dir/$1.theme" ] || return 1
    # parse in a subshell, so a malformed palette can neither abort this
    # shell (POSIX sh exits on a special builtin error) nor load partially
    # while reporting success
    # shellcheck source=/dev/null
    ( . "$theme_dir/$1.theme" ) || return 1
    # a theme that lacks an ST_ color must not inherit it from the last one
    _theme_i=0
    while [ "$_theme_i" -lt 16 ]; do
        unset "ST_$_theme_i"
        _theme_i=$((_theme_i + 1))
    done
    set -a
    # shellcheck source=/dev/null
    . "$theme_dir/$1.theme"
    set +a
}
