#!/bin/sh
# Read a page or perform one explicit action. Arguments are never shell code.
export LC_ALL=C
sink=@DEFAULT_AUDIO_SINK@
source=@DEFAULT_AUDIO_SOURCE@
themes=$HOME/.local/share/backgrounds
cache=${XDG_CACHE_HOME:-$HOME/.cache}/dwm-wallpaper

# Action, stable identifier, icon, label, hint, slider percentage.
item() {
    printf '%s\t%s\t%s\t%s\t%s\t%s\n' "$1" "$2" "$3" "$4" "$5" "${6:--1}"
}

toggle() {
    case "$5" in
        yes|enabled|true) item "$1" off "$2" "$3" "$4" ;;
        no|disabled|false) item "$1" on "$2" "$3" "Вимкнено" ;;
        *) item info "$1" "$2" "$3" "Недоступно" ;;
    esac
}

level() {
    state=$(wpctl get-volume "$2") || state=
    percent=$(printf '%s\n' "$state" | awk '$1 == "Volume:" {printf "%.0f", $2 * 100}')
    case "$state" in
        *MUTED*) hint="Вимк. $percent%" ;;
        *) hint="$percent%" ;;
    esac
    if [ -n "$percent" ]; then
        item "$1" - "$3" "$4" "$hint" "$percent"
    else
        item info "$1" "$3" "$4" "Недоступно"
    fi
}

wifi_state() {
    wifi=$(nmcli -t -f WIFI general)
    network=$(nmcli -t -e no -f IN-USE,SSID device wifi list --rescan no |
        sed -n 's/^\*://p' | head -n 1 | tr '\t\r' '  ')
    [ -n "$network" ] || network="Увімкнено"
    [ "$wifi" = disabled ] && network="Вимкнено"
    [ -n "$wifi" ] || network="Недоступно"
}

bt_state() {
    bt=$(bluetoothctl show | awk '/Powered:/ {print $2; exit}')
    case "$bt" in
        yes) bt_hint="Увімкнено" ;;
        no) bt_hint="Вимкнено" ;;
        *) bt_hint="Недоступно" ;;
    esac
}

devices() {
    current=$(pactl "get-default-$1")
    pactl --format=json list "${1}s" | jq -r --arg default "$current" --arg type "$1" '
        .[] | select(.name | endswith(".monitor") | not) |
        [$type, .index, (if $type == "sink" then "" else "" end),
         (.description // .name), (if .name == $default then "✓" else "" end), -1] | @tsv'
}

case "$1" in
list)
    case "$2" in
    main)
        level volume "$sink" "" "Гучність"
        light=$(brightnessctl -c backlight -m info | awk -F, '{sub(/%/,"",$4); print $4; exit}')
        if [ -n "$light" ]; then
            item brightness - "" "Яскравість" "$light%" "$light"
        else
            item info brightness "" "Яскравість" "Недоступно"
        fi
        level mic "$source" "" "Мікрофон"
        toggle dnd "" "Не турбувати" "Увімкнено" "$(dunstctl is-paused)"
        item page audio "" "Звукові пристрої" "›"
        wifi_state
        item page wifi "" "Wi-Fi" "$network  ›"
        bt_state
        item page bluetooth "" "Bluetooth" "$bt_hint  ›"
        current=$(head -n 1 "$cache" 2>/dev/null)
        item page theme "" "Тема" "${current:-—}  ›"
        item lock - "" "Заблокувати екран" "Alt+Shift+X"
        battery=
        for file in /sys/class/power_supply/BAT*/capacity; do
            if [ -r "$file" ]; then battery="$(cat "$file")%  "; break; fi
        done
        item power - "" "Живлення" "${battery}›" ;;
    audio)
        level volume "$sink" "" "Гучність"
        level mic "$source" "" "Мікрофон"
        devices sink
        devices source ;;
    wifi)
        wifi_state
        item nmtui - "" "Вибрати мережу" "nmtui  ›"
        toggle wifi "" "Wi-Fi" "$network" "$wifi" ;;
    bluetooth)
        bt_state
        toggle bluetooth "" "Bluetooth" "$bt_hint" "$bt"
        if [ "$bt" = yes ]; then
            connected=$(bluetoothctl devices Connected)
            bluetoothctl devices Paired | while read -r kind mac name; do
                [ "$kind" = Device ] || continue
                case "$connected" in
                    *"Device $mac "*) item disconnect "$mac" "" "$name" "✓" ;;
                    *) item connect "$mac" "" "$name" "Підключити" ;;
                esac
            done
        fi ;;
    theme)
        current=$(head -n 1 "$cache" 2>/dev/null)
        for f in "$themes"/*.theme; do
            [ -r "$f" ] && [ -r "${f%.theme}.png" ] || continue
            name=${f##*/}; name=${name%.theme}
            case "$name" in *[!a-zA-Z0-9._-]*|loop|pick) continue ;; esac
            mark=
            [ "$name" != "$current" ] || mark="✓"
            item theme "$name" "" "$name" "$mark"
        done ;;
    *) exit 2 ;;
    esac ;;
act)
    case "$2" in
    volume|mic)
        target=$sink
        [ "$2" != mic ] || target=$source
        case "$4" in
            [0-9]*%) exec wpctl set-volume -l 1.0 "$target" "$4" ;;
            [0-9]*%+) exec wpctl set-volume -l 1.0 "$target" "$4" ;;
            [0-9]*%-) exec wpctl set-volume "$target" "$4" ;;
            toggle) exec wpctl set-mute "$target" toggle ;;
        esac ;;
    brightness)
        case "$4" in
            0%) exec brightnessctl -c backlight set 1% ;;
            [0-9]*%|[0-9]*%+|[0-9]*%-) exec brightnessctl -c backlight set "$4" ;;
        esac ;;
    dnd) exec dunstctl set-paused toggle ;;
    wifi) exec nmcli radio wifi "$3" ;;
    bluetooth) exec bluetoothctl power "$3" ;;
    connect|disconnect) exec bluetoothctl --timeout 8 "$2" "$3" ;;
    sink|source) exec pactl "set-default-$2" "$3" ;;
    theme) exec dwm-wallpaper "$3" ;;
    esac
    exit 2 ;;
*) exit 2 ;;
esac
