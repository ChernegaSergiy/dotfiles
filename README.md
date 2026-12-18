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
| `dwm-control` | Desktop controls, device selection, calendar, search and session actions |
| `dwm-greeter` | Login screen for `greetd` |
| `yazi-fm1` | Lets other programs open Yazi on a given file through D-Bus |
| `theme.h` | Header that reads the current theme file (not a program) |

## Installation

### Requirements

- A C compiler, `make` and `pkg-config`.
- The X11 development packages listed in each program's `config.mk` or `Makefile`. `dwm-control` and `dwm-greeter` require Xft and fontconfig. `dwm-control` also requires Xinerama and Xext (Shape).
- The `glib2` development headers (`gio-2.0`) for `yazi-fm1`.

### Copy the files

- **New account:** copy the contents of `home/` into your home directory and keep the executable permissions.
- **Existing account:** compare the files before you copy them.

Keep `theme.h` and the shared `ui/` directory alongside the program directories in `~/suckless/`. All control center pages share the drawing code and a single popup window.

### Build and install

```sh
make -C ~/suckless/dwm
install -m 755 ~/suckless/dwm/dwm ~/.local/bin/dwm
for app in dmenu dwm-control st slstatus yazi-fm1; do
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
| `dwm-volume`, `dwm-brightness` | Volume and brightness keys use `wpctl` and `brightnessctl` with `dwm-control osd` and a `dunstify` fallback |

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

Programs that start later (dmenu, dwm-control, st) read the theme file when they start.

### Who reads the theme file

| Reader | How |
| --- | --- |
| dwm, dmenu, dwm-control, st, dwm-greeter | `home/suckless/theme.h` |
| `dwm-start`, `dwm-wallpaper`, `dwm-askpass` and the other scripts | `~/.local/lib/dwm/theme.sh` |

The C programs use a built-in dark palette when no theme can be read at startup.
`st` also uses defaults for individual missing or invalid colors. If a later
reload fails or finds no usable terminal colors, `st` keeps its previous palette.

### Keys of a theme file

| Keys | Used for |
| --- | --- |
| `DWM_BG`, `DWM_FG`, `DWM_BORDER`, `DWM_ACCENT`, `DWM_ON_ACCENT` | dwm, dmenu, dwm-control, the greeter |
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
| Left click on the network or battery block | Open Wi-Fi or battery details |
| Left click on the date or time | Open the calendar |
| Left click on CPU or RAM | Open the control center |
| Left click on the keyboard layout | Open command search |
| Middle click on the status text | Open a terminal |
| Right click on the status text | Open the control center |

## Desktop appearance

The dwm bar, greeter and popups share the fonts and row height in
`home/suckless/ui/metrics.h`. Rebuild each program after changing those settings.
The popups use the same one-pixel border, half-font padding and accent colors.
Their widths are measured in calendar cells.

### Window placement

- Left-clicking a status block centers its popup under that block. dwm passes
  the block center as `--anchor X Y` in root-window coordinates. The popup
  stays within the monitor that received the click.
- Right-clicking the status opens the control center at the right edge.
  Direct launches use the monitor under the pointer. Search opens at the
  top center, power in the middle of the screen and other pages at the top
  right. Top-aligned windows start below the bar when it is visible.
- Child pages and confirmations keep the original width and upper-left
  corner. Only the bottom edge moves. A nested calendar centers its grid
  inside the existing window.
- Volume and brightness indicators appear at the bottom center for 1.3 seconds.
  They leave keyboard focus alone and ignore clicks. Run `dwm-control osd volume 65`,
  `dwm-control osd volume muted` or `dwm-control osd brightness 40` to
  display an indicator without changing a device setting.
- Dunst notifications appear in the upper right with 12 pixels of space
  below the standard 28-pixel bar and 12 pixels at the right edge.

## Control center

Right-click the status text to open `dwm-control`. Use `Alt+Shift+P` for
system commands and `Alt+P` for the application launcher (`dmenu_run`).
Run `dwm-control --help` to list pages. For example, `dwm-control audio`
opens the audio page directly. Add `--preview` to read live values and
print action requests without changing settings.

| Page | Controls |
| --- | --- |
| `main` | Volume, brightness, microphone, Do Not Disturb and links to other pages |
| `search` | Find pages, screenshots, playback controls and other desktop commands |
| `calendar` | Browse months with Left/Right or the wheel, years with Up/Down, and return to today with Home or `t` |
| `audio` | Adjust levels, mute and select default outputs and inputs |
| `brightness` | Backlight slider and presets |
| `wifi` | Toggle Wi-Fi or select a network using `nmtui connect` in st |
| `bluetooth` | Toggle Bluetooth and connect or disconnect paired devices |
| `display` | See active outputs and choose the primary XRandR output |
| `battery` | Charge, status, capacity, power and cycle count when reported by the battery |
| `notifications` | Pause Dunst or select a history entry to show it again |
| `theme` | Apply a wallpaper and palette via `dwm-wallpaper` |
| `power` | Lock, suspend, log out, reboot or shut down |

### Navigation

- Use Up/Down, Tab, Shift+Tab or the wheel to navigate. Enter or a click activates the row.
- Right opens a submenu. Left goes back, just like Escape.
- With an empty filter, use `+` and `-` for 5% steps on the selected slider.
  Scroll directly over the track to adjust it or click it to set a level.
  Enter or Space on volume or microphone toggles mute. Enter on brightness opens presets.
- Type to filter a list. Search matches Ukrainian and English keywords in any order.
  Backspace removes one character and Ctrl+U clears the filter.
- Escape clears the filter, goes back to the previous page or closes the window.
  Right-click or click the back arrow to go back. Clicking outside closes the window.
- Lock runs `/usr/local/bin/slock`. Suspend runs `systemctl suspend`.
  Logout ends the current login session with `loginctl terminate-session self`.
  Logout, reboot and shutdown ask for confirmation with Cancel selected.

### Configuration and compatibility

Edit `home/suckless/dwm-control/config.h` for the page registry, shortcuts,
commands and refresh interval. The Makefile installs a single binary and
three links. `dwm-calendar`, `dwm-palette` and `dwm-power` open `calendar`,
`search` and `power` respectively. Remove the old separate builds from
custom installation scripts so they cannot overwrite the links.

The dwm setting `STATUS_PAGES` maps the blocks separated by ` • ` in slstatus
to pages. If the number of blocks differs, left click opens the calendar.
Rebuild dwm and start a new session for changes to the bindings.

The helper `$PREFIX/lib/dwm/control.sh` uses `wpctl`, `pactl`, `jq`,
`brightnessctl`, `dunstctl`, `nmcli`, `nmtui`, `bluetoothctl`, `xrandr` and
GNU `timeout`. Live device pages refresh every three seconds while open.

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
