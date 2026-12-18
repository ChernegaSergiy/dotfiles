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

backlight() {
    light=$(brightnessctl -c backlight -m info | awk -F, '{sub(/%/,"",$4); print $4; exit}')
    if [ -n "$light" ]; then
        item brightness - "" "Яскравість" "$light%" "$light"
    else
        item info brightness "" "Яскравість" "Недоступно"
    fi
}

battery() {
    for dir in /sys/class/power_supply/BAT*; do
        [ -r "$dir/capacity" ] || continue
        item info charge "" "${dir##*/}" "$(cat "$dir/capacity")%"
        case "$(cat "$dir/status")" in
            Charging) status="Заряджається" ;;
            Discharging) status="Розряджається" ;;
            Full) status="Заряджено" ;;
            *) status="Не заряджається" ;;
        esac
        item info status "" "Стан" "$status"
        for unit in energy charge; do
            [ -r "$dir/${unit}_full" ] && [ -r "$dir/${unit}_full_design" ] || continue
            health=$(awk 'NR==1 {full=$1} NR==2 && $1>0 {printf "%.0f%%", full*100/$1}' \
                "$dir/${unit}_full" "$dir/${unit}_full_design")
            [ -z "$health" ] || item info health "" "Місткість від проєктної" "$health"
            break
        done
        if [ -r "$dir/power_now" ]; then
            item info rate "" "Потужність" "$(awk '{printf "%.1f W", $1/1000000}' "$dir/power_now")"
        fi
        if [ -r "$dir/cycle_count" ]; then
            item info cycles "" "Цикли" "$(cat "$dir/cycle_count")"
        fi
    done
}

case "$1" in
list)
    case "$2" in
    main)
        level volume "$sink" "" "Гучність"
        backlight
        level mic "$source" "" "Мікрофон"
        toggle dnd "" "Не турбувати" "Увімкнено" "$(dunstctl is-paused)"
        item page audio "" "Звукові пристрої" "›"
        wifi_state
        item page wifi "" "Wi-Fi" "$network  ›"
        bt_state
        item page bluetooth "" "Bluetooth" "$bt_hint  ›"
        current=$(head -n 1 "$cache" 2>/dev/null)
        item page theme "" "Тема" "${current:-—}  ›"
        item page display "" "Монітори" "›"
        item page calendar "" "Календар" "$(date +%d.%m)  ›"
        item page notifications "" "Сповіщення" "$(dunstctl count history)  ›"
        battery=
        for file in /sys/class/power_supply/BAT*/capacity; do
            if [ -r "$file" ]; then battery="$(cat "$file")%  "; break; fi
        done
        [ -z "$battery" ] || item page battery "" "Батарея" "${battery}›"
        item page power "" "Живлення" "›"
        item page search "" "Пошук команд" "Alt+Shift+P" ;;
    brightness)
        backlight
        for pct in 10 25 50 75 100; do
            item preset "$pct" "" "$pct%" ""
        done ;;
    battery)
        battery
        item page brightness "" "Яскравість" "›" ;;
    display)
        item info display "" "Вибрати основний монітор" ""
        xrandr --query | awk '$2=="connected" {
            primary = $3=="primary"; size = primary ? $4 : $3
            if (size !~ /^[0-9]+x[0-9]+[+-]/) next
            sub(/[+-].*/, "", size)
            printf "primary\t%s\t\t%s\t%s%s\t-1\n", $1, $1, size, primary ? "  ✓" : ""
        }'
        item page brightness "" "Яскравість" "›" ;;
    notifications)
        toggle dnd "" "Не турбувати" "Увімкнено" "$(dunstctl is-paused)"
        dunstctl history | jq -r '
            .data[0][]? | select(.id.data != null) |
            ["notify", .id.data, "", (.summary.data // "—")[:100],
             (.appname.data // "")[:32], -1] | @tsv' ;;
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
    preset) exec brightnessctl -c backlight set "$3%" ;;
    primary) exec xrandr --output "$3" --primary ;;
    notify) exec dunstctl history-pop "$3" ;;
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
