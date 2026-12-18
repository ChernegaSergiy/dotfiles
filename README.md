# dwm setup for Fedora

[![License: CSSM Unlimited License v2.0](https://img.shields.io/badge/License-CSSM%20Unlimited%20License%20v2.0-blue.svg?logo=opensourceinitiative)](LICENSE)

A dwm desktop where the theme file supplies colors to the theme-aware programs and session scripts.

- `home/` mirrors the layout of your home directory.
Most programs in `home/suckless/` come with source code and a `config.h` used to build them.
- The st build has ring-buffer scrollback and SIXEL graphics.

## Screenshots

| Desktop | Wallpaper |
| :---: | :---: |
| ![Tiled terminals in dwm](docs/screenshots/00-desktop.png) | ![Static wallpaper and status bar](docs/screenshots/01-wallpaper.png) |
| **Fastfetch** | **Launcher** |
| ![fastfetch in a floating st terminal](docs/screenshots/02-fastfetch.png) | ![dmenu and a Dunst notification](docs/screenshots/03-launcher.png) |
| **Greeter** | **File manager** |
| ![dwm-greeter login screen](docs/screenshots/04-greeter.png) | ![Yazi file manager with SIXEL preview in st](docs/screenshots/05-yazi.png) |
| **Viewers** | **Browser** |
| ![Zathura PDF viewer and feh image viewer](docs/screenshots/06-zathura.png) | ![Firefox in dwm](docs/screenshots/07-firefox.png) |

## Programs

| Program | What it does |
| --- | --- |
| `dwm` | Window manager and status bar |
| `st` | Terminal |
| `dmenu` | Launcher |
| `slstatus` | Text in the status bar |
| `slock` | Screen locker |
| `dwm-control` | Live desktop controls and device selection |
| `dwm-palette` | Searchable desktop commands |
| `dwm-power` | Centered power and session menu |
| `dwm-calendar` | Month calendar that drops down below the bar |
| `dwm-greeter` | Login screen for `greetd` |
| `yazi-fm1` | Lets other programs open Yazi on a given file through D-Bus |
| `theme.h` | Header that reads the current theme file (not a program) |

## Installation

### Requirements

- A C compiler, `make` and `pkg-config`.
- The X11 development packages listed in each program's `config.mk` or `Makefile`. `dwm-calendar`, `dwm-control`, `dwm-palette`, `dwm-power` and `dwm-greeter` require Xft and fontconfig. The calendar, control center, palette and power menu also require Xinerama.
- The `glib2` development headers (`gio-2.0`) for `yazi-fm1`.

### Copy the files

- **New account:** copy the contents of `home/` into your home directory and keep the executable permissions.
- **Existing account:** compare the files before you copy them.

Keep `theme.h` and the shared `ui/` directory alongside the program directories in `~/suckless/`. The calendar, control center, palette and power menu compile their own copies of the shared drawing and popup code.

### Build and install

```sh
make -C ~/suckless/dwm
install -m 755 ~/suckless/dwm/dwm ~/.local/bin/dwm
for app in dmenu dwm-calendar dwm-control dwm-palette dwm-power st slstatus yazi-fm1; do
    make -C "$HOME/suckless/$app" PREFIX="$HOME/.local" install || break
done
make -C ~/suckless/slock
sudo make -C ~/suckless/slock install
make -C ~/suckless/dwm-greeter
sudo make -C ~/suckless/dwm-greeter install
```

### Register the session

1. Install `system/usr/share/xsessions/dwm.desktop` in `/usr/share/xsessions/`. The entry runs `~/.local/bin/dwm-start` from the home directory of the user who signs in.
2. In `slstatus/config.h`, check that the network interface and battery names match your hardware.

### Touchpad (optional)

To get natural scrolling and tap-to-click in X11, run this from the repository root and start a new X11 session:

```sh
sudo install -Dm644 system/etc/X11/xorg.conf.d/30-touchpad.conf /etc/X11/xorg.conf.d/30-touchpad.conf
```

## Session

`~/.local/bin/dwm-start` starts the session. It picks a theme, passes the environment on to D-Bus and `systemd --user`, and then starts these programs:

- `picom`, if it is installed.
- `setxkbmap` with the `us` and `ua` layouts.
- `dwm-wallpaper`, which sets the wallpaper and recolors the session.
- `udiskie` for removable drives.
- `cmd-polkit-agent` with the `dwm-askpass` prompt.
- The XDG desktop portals (`home/.config/xdg-desktop-portal/portals.conf` sets `default=gtk`).
- `xss-lock`, which runs `slock` on suspend and screensaver events.
- `slstatus`.
- `dwm`, which replaces the script and ends the session when it exits.

The environment that `dwm-start` passes on holds `DISPLAY`, `XAUTHORITY`, `PATH`, `XDG_SESSION_TYPE`, `XDG_CURRENT_DESKTOP`, `XDG_SESSION_DESKTOP` and the theme palette. D-Bus and `systemd --user` need it for `yazi-fm1`, the desktop portals and Flatpak apps.

### Scripts

All of them are in `~/.local/bin/`.

| Script | What it does |
| --- | --- |
| `dwm-start` | Starts the session |
| `dwm-wallpaper` | Switches the wallpaper and the theme |
| `dwm-theme-dunst` | Restarts Dunst in the colors of the theme |
| `dwm-theme-st` | Recolors the open st terminals |
| `dwm-askpass` | Password prompt for `cmd-polkit-agent`, built on dmenu; needs `jq` |
| `dwm-screenshot` | Takes a screenshot with `area` or `full`; uses `maim`, `xclip` and `notify-send` |
| `dwm-volume`, `dwm-brightness` | Volume and brightness keys; they use `wpctl`, `brightnessctl` and `dunstify` |

The media keys also use `playerctl`.

### Fonts and polkit

- The dwm bar uses JetBrains Mono for text and Symbols Nerd Font for icons.
- The session also uses JetBrainsMono Nerd Font Mono.
- The original setup uses `cmd-polkit` built from commit `b85a4cab9f42dbe92e21f648ccfb981f7a879aeb`. [cmd-polkit source](https://github.com/OmarCastro/cmd-polkit)

## Themes

A theme is a pair of files in `~/.local/share/backgrounds/`: `name.png` and `name.theme`. The `.theme` file is the only place where colors are written down. The bundled theme is `pastel-indigo`.

### Switching

```sh
dwm-wallpaper                # a random theme
dwm-wallpaper pastel-indigo  # a given theme
dwm-wallpaper loop           # a random theme every 15 minutes
```

- `loop` waits `WALLPAPER_INTERVAL` seconds if that variable is set. It is commented out in `dwm-start`; enable it there or run it by hand.
- `dwm-start` applies the login theme with the same command.
- If the wallpaper cannot be set, the previous theme stays current.
- `dwm-wallpaper` needs `xprop`.

### What a switch does

1. `feh` sets the wallpaper, and the name of the theme goes to `${XDG_CACHE_HOME:-$HOME/.cache}/dwm-wallpaper`.
2. `dwm-wallpaper` writes the name to the `_DWM_PALETTE` property of the root window. dwm sees the change, reads the theme file again and recolors the bar and the borders.
3. `dwm-theme-dunst` restarts Dunst, and `dwm-theme-st` recolors the open st terminals.
4. The `DWM_*` palette goes to D-Bus and `systemd --user`.

Programs that start later (dmenu, dwm-calendar, dwm-control, dwm-palette, dwm-power, st) read the theme file when they start.

### Who reads the theme file

| Reader | How |
| --- | --- |
| dwm, dmenu, dwm-calendar, dwm-control, dwm-palette, dwm-power, st, dwm-greeter | `home/suckless/theme.h` |
| `dwm-start`, `dwm-wallpaper`, `dwm-askpass` and the other scripts | `~/.local/lib/dwm/theme.sh` |

The C programs use a built-in dark palette when no theme can be read at startup.
`st` also uses defaults for individual missing or invalid colors. If a later
reload fails or finds no usable terminal colors, `st` keeps its previous palette.

### Keys of a theme file

| Keys | Used for |
| --- | --- |
| `DWM_BG`, `DWM_FG`, `DWM_BORDER`, `DWM_ACCENT`, `DWM_ON_ACCENT` | dwm, dmenu, dwm-calendar, dwm-control, dwm-palette, dwm-power, the greeter |
| `DWM_ST_BG`, `DWM_ST_FG` | Terminal background and text |
| `ST_0` ... `ST_15` | Terminal ANSI palette |
| `DUNST_FRAME`, `DUNST_FG`, `DUNST_CRITICAL_FG` | Notifications |
| `GREETER_ERROR` | Error text of the greeter |

### Add a theme

Put `name.png` and `name.theme` in `~/.local/share/backgrounds/`. Use an existing `.theme` file as a template.

## Keyboard and mouse shortcuts

`Alt` is the dwm modifier key.

### Session and applications

| Shortcut | Action |
| --- | --- |
| `Alt+Shift+Enter` | Open a terminal (st) |
| `Alt+P` | Open the launcher (dmenu) |
| `Alt+Shift+C` | Close the focused window |
| `Alt+Shift+P` | Search desktop commands |
| `Alt+Shift+X` | Lock the screen (slock) |
| `Alt+Shift+Q` | Quit dwm |
| `Super+Space` | Switch the keyboard layout (us/ua) |

### Windows and layouts

| Shortcut | Action |
| --- | --- |
| `Alt+J` / `Alt+K` | Focus the next / previous window |
| `Alt+Enter` | Move the focused window to the master area |
| `Alt+H` / `Alt+L` | Shrink / grow the master area |
| `Alt+I` / `Alt+D` | Increase / decrease the number of master windows |
| `Alt+T` / `Alt+F` / `Alt+M` | Tiled / floating / monocle layout |
| `Alt+Space` | Switch to the previous layout |
| `Alt+Shift+Space` | Toggle floating for the focused window |
| `Alt+B` | Show or hide the bar |

### Tags and monitors

| Shortcut | Action |
| --- | --- |
| `Alt+1`...`Alt+9` | View a tag |
| `Alt+Shift+1`...`9` | Move the focused window to a tag |
| `Alt+Ctrl+1`...`9` | Add or remove a tag from the view |
| `Alt+Ctrl+Shift+1`...`9` | Add or remove a tag on the focused window |
| `Alt+Tab` | Return to the previous view |
| `Alt+0` | View all tags |
| `Alt+Shift+0` | Show the focused window on all tags |
| `Alt+,` / `Alt+.` | Focus the previous / next monitor |
| `Alt+Shift+,` / `Alt+Shift+.` | Move the focused window to the previous / next monitor |

### Screenshots and media

| Shortcut | Action |
| --- | --- |
| `Print` | Capture a selected area |
| `Shift+Print` | Capture the whole screen |
| Volume up / down / mute keys | Control the volume |
| Brightness up / down keys | Control the screen brightness |
| Play / next / previous keys | Control media playback |

Screenshots are saved to `~/Pictures` and copied to the clipboard.

### Mouse

| Action | Result |
| --- | --- |
| `Alt` + left / right drag | Move / resize a window |
| `Alt` + middle click on a window | Toggle floating |
| Left / right click on a tag | View the tag / add or remove it from the view |
| `Alt` + left / right click on a tag | Move the window to the tag / add or remove the tag |
| Left / right click on the layout symbol | Previous layout / monocle layout |
| Middle click on the window title | Move the window to the master area |
| Left click on the status text | Open the calendar |
| Middle click on the status text | Open a terminal |
| Right click on the status text | Open the control center |

## Desktop appearance

The dwm bar, greeter and popups share the fonts and row height in
`home/suckless/ui/metrics.h`. Rebuild each program after changing those settings.
The popups use the same one-pixel border, half-font padding and accent colors.
Their widths are measured in calendar cells.

`ui/popup.c` aligns the calendar and control center to the right edge and centers the other menus
on the monitor under the pointer. Each popup starts directly below the visible
dwm bar or at the top of the monitor when the bar is hidden. Filtering and
confirmation dialogs move only the bottom edge.

## Control center

Right-click the status text or choose **Центр керування** in the command palette.
Run `dwm-control` directly, optionally with `audio`, `wifi`, `bluetooth` or `theme`.
Add `--preview` to read live values and print requested actions without applying them.

- Type to filter the current page. Up/Down and Tab move the selection.
- Use Left/Right or the wheel over a slider for 5% steps. Click the track to set a level.
- Enter, Space or a click opens a page or toggles a setting. On volume and microphone rows this toggles mute.
- Escape clears the filter, returns to the main page or closes the panel.
- Audio lists default outputs and inputs. Wi-Fi opens `nmtui connect` in st for network selection.
  Bluetooth lists paired devices. Selecting a theme runs `dwm-wallpaper` and closes the panel.

The Makefile installs `control.sh` under `$PREFIX/lib/dwm/`. It uses `wpctl`,
`pactl`, `jq`, `brightnessctl`, `dunstctl`, `nmcli`, `nmtui`, `bluetoothctl` and
GNU `timeout`. The panel refreshes every three seconds while open.

## Command palette

`Alt+Shift+P` opens `dwm-palette` on the monitor under the pointer.
Type Ukrainian or English search terms in any order, such as `знімок` or
`screen area`. The list also matches shortcuts and program names.

- Use Up/Down, Tab, Shift+Tab or the scroll wheel to move through results.
- Enter or a left click runs the selected command. Escape or an outside click closes the palette.
- Backspace removes one character. Ctrl+U clears the search.
- Run `dwm-palette --preview` to print the selected label without executing a command.

Edit `home/suckless/dwm-palette/config.h` and rebuild the palette to change
the list. Commands run with fixed arguments. Search text is never executed.

## Power menu

Run `dwm-power` directly or select it in the command palette. It reads
the current theme at launch. Edit `home/suckless/dwm-power/config.h` to
change the Ukrainian labels or commands.

- Use Up/Down, `j`/`k` or Tab to select an action. Press Enter or click to activate it.
- Lock runs `/usr/local/bin/slock`. Suspend runs `systemctl suspend`.
- Logout ends the current login session with `loginctl terminate-session self`.
  Reboot and power off use `systemctl`. A `›` marks actions that ask for confirmation with Cancel selected.
- Escape goes back or closes the menu. Clicking outside closes it.
- Run `dwm-power --preview` to print the selected action without executing it.

## Calendar

`home/suckless/dwm-calendar/` is a month calendar built with `drw.c`. It drops down below the bar in the colors of the current theme. Left-click the status text to open it.

| Key | Action |
| --- | --- |
| Left / Right arrow, scroll wheel | Change the month |
| Up / Down arrow | Change the year |
| `Home` | Return to today |
| `Escape`, `q`, a click outside | Close |

## Greeter

`home/suckless/dwm-greeter/` is a `greetd` greeter written in C and built with the `drw.c` of dwm.

### What it shows

- A top bar with the host name, battery, keyboard layout and clock.
- A filterable menu at the bottom. It lists the X11 and Wayland sessions it finds, custom commands, users, themes, `reboot` and `poweroff`.
- Password entry without any echo.
- A `--preview` mode.

### Source files

| File | Contents |
| --- | --- |
| `greetd.c` | The `greetd` client |
| `session.c` | Session discovery and start commands |
| `dwm-greeter.c` | The interface |

### Colors

The greeter takes its colors from the `.theme` file of each background. `GREETER_ERROR` sets the color of the error text. It defaults to `#f38ba8`, which suits dark themes.

### Run it with `greetd`

1. Install `dwm-greeter` and `dwm-xinit` with `sudo make -C ~/suckless/dwm-greeter install`. `dwm-xinit` avoids the `startx` SELinux domain transitions under `greetd`.
2. Copy the `.png` and `.theme` files of your backgrounds to `/usr/local/share/dwm-greeter/backgrounds/`.
3. Copy JetBrains Mono and Symbols Nerd Font to `/usr/local/share/fonts/`.
4. Set the command in `/etc/greetd/config.toml`:

```toml
command = "/usr/local/bin/dwm-xinit /usr/local/bin/dwm-greeter"
```

## File manager

Yazi is configured in `home/.config/yazi/`.

| File | Purpose |
| --- | --- |
| `yazi.toml` | Opens images with `feh` and PDFs with `zathura` |
| `theme.toml` | Matches the Powerlevel10k separators and status bar colors |
| `init.lua` | Draws the space indicator padding at full cell height without interfering with glyph padding, if you customize it |

Zathura is configured in `home/.config/zathura/zathurarc`.

### Default applications

| File | Purpose |
| --- | --- |
| `home/.config/mimeapps.list` | Default handlers: `yazi.desktop` for directories, `feh.desktop` for images, `org.pwmt.zathura-pdf-poppler.desktop` for PDFs |
| `home/.local/share/applications/yazi.desktop` | Opens directories with `st -e yazi %f` |
| `home/.local/share/applications/feh.desktop` | Opens images with `feh` |
| `home/.local/share/dbus-1/services/org.freedesktop.FileManager1.service` | Lets `yazi-fm1` answer D-Bus `ShowItems` requests, so Yazi opens on the target file |

### Previews

Previews render in `st` through SIXEL.

- Images and PDFs: PDF pages need `pdftoppm` from `poppler-utils`.
- Archives: `7z`.
- JSON: `jq`.

### Optional tools

The search and jump actions (`z`, `Z`, `s`, `S`) use `fzf`, `zoxide`, `fd-find` and `ripgrep`.

## Shell

The setup uses Zsh with Oh My Zsh, the Powerlevel10k theme, the bundled `git` plugin and zsh-syntax-highlighting from `~/zsh-syntax-highlighting/`. The settings are in `home/.zshrc` and `home/.p10k.zsh`.

Install the components before you copy the files, because the Oh My Zsh installer replaces an existing `~/.zshrc`:

```sh
sudo dnf install zsh git curl
sh -c "$(curl -fsSL https://raw.githubusercontent.com/ohmyzsh/ohmyzsh/master/tools/install.sh)"
git clone --depth=1 https://github.com/romkatv/powerlevel10k.git ~/.oh-my-zsh/custom/themes/powerlevel10k
git clone --depth=1 https://github.com/zsh-users/zsh-syntax-highlighting.git ~/zsh-syntax-highlighting
```

The configuration adds `~/.local/bin` to `PATH`. It also loads NVM and the system command-not-found handler when they are available.

## Contributing

Contributions are welcome and appreciated! Here's how you can contribute:

1. Fork the project
2. Create your feature branch (`git checkout -b feature/AmazingFeature`)
3. Commit your changes (`git commit -m 'Add some AmazingFeature'`)
4. Push to the branch (`git push origin feature/AmazingFeature`)
5. Open a Pull Request

Please make sure to update tests as appropriate and adhere to the existing coding style.

## License

The original files in this repository are licensed under the CSSM Unlimited License v2.0 (CSSM-ULv2). See [LICENSE](LICENSE).

The suckless programs under `home/suckless/` keep their own licenses. See the `LICENSE` file in each program's directory.
