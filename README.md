# Сетап dwm для Fedora

У `home/` збережено файли відносно домашнього каталогу. У `home/suckless/` кожен компонент містить вихідний код і діючий `config.h`. Збірка dwm включає XEmbed-трей. Статична й жива версії шпалер лежать у `home/.local/share/backgrounds/`.

## Відновлення

У новому обліковому записі скопіюй вміст `home/` до домашнього каталогу зі збереженням прав на виконання. Для вже налаштованого облікового запису спершу порівняй відповідні файли. Збери програми з компілятором C, make та заголовками бібліотек X11, зазначеними у відповідних `config.mk`.

```sh
make -C ~/suckless/dwm
install -m 755 ~/suckless/dwm/dwm ~/.local/bin/dwm-tray
for app in dmenu st slstatus; do
    make -C "$HOME/suckless/$app" PREFIX="$HOME/.local" install || break
done
make -C ~/suckless/slock
sudo make -C ~/suckless/slock install
```

Файл `system/usr/share/xsessions/dwm.desktop` реєструє сесію в дисплейному менеджері. Встанови його до `/usr/share/xsessions/`. Для іншого імені користувача зміни абсолютний шлях у полі `Exec`. У `slstatus/config.h` звір назви мережевого інтерфейсу й батареї з новим пристроєм.

## Компоненти сесії

Сесію запускає `~/.local/bin/dwm-start`. Вона використовує JetBrainsMono Nerd Font Mono, Dunst, picom, feh, setxkbmap, udiskie, xss-lock, портали XDG і cmd-polkit-agent. У вихідному сетапі cmd-polkit зібрано з ревізії `b85a4cab9f42dbe92e21f648ccfb981f7a879aeb`. [Вихідний код cmd-polkit](https://github.com/OmarCastro/cmd-polkit)

Для мультимедійних клавіш потрібні wpctl, brightnessctl, dunstify та playerctl. Для скриншотів використовуються maim і xclip.

## Шпалери

Готовий `summer-harbor.mp4` відтворює скрипт `dwm-live-wallpaper` через GTK 3 і GStreamer в X11. Він використовує системний Python із PyGObject та Cairo, плагін ximagesink і декодер MPEG-4. `summer-harbor.png` встановлюється як статичний фон.

Для повторного рендеру збережено шари, скрипти сцени й вихідний кліп `~/Відео/IMG_0182.MP4`. Після відновлення файлів виконай `python3 ~/.local/share/backgrounds/harbor-scene/render.py`. Потрібні NumPy, OpenCV та FFmpeg.
