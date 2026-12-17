# dwm setup for Fedora

[![License: CSSM Unlimited License v2.0](https://img.shields.io/badge/License-CSSM%20Unlimited%20License%20v2.0-blue.svg?logo=opensourceinitiative)](LICENSE)

The `home/` directory mirrors the layout of your home directory. Each component in `home/suckless/` includes its source code and the `config.h` used to build it. The st build includes ring-buffer scrollback and SIXEL graphics support.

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

## Restore the setup

For a new account, copy the contents of `home/` into your home directory, preserving executable permissions. For an existing account, compare the files before copying them. To build the programs, you need a C compiler, make, `pkg-config`, the X11 development headers specified in each component’s `config.mk`, and `glib2` development headers (`gio-2.0`) for `yazi-fm1`.

```sh
make -C ~/suckless/dwm
install -m 755 ~/suckless/dwm/dwm ~/.local/bin/dwm
for app in dmenu dwm-calendar st slstatus yazi-fm1; do
    make -C "$HOME/suckless/$app" PREFIX="$HOME/.local" install || break
done
make -C ~/suckless/slock
sudo make -C ~/suckless/slock install
make -C ~/suckless/dwm-greeter
sudo make -C ~/suckless/dwm-greeter install
```

Install `system/usr/share/xsessions/dwm.desktop` in `/usr/share/xsessions/` to register the session with your display manager. The entry launches `~/.local/bin/dwm-start` from the home directory of the user signing in. Check that the network interface and battery names in `slstatus/config.h` match your hardware.

To enable natural scrolling and tap-to-click for touchpads in X11, run the following from the repository root and start a new X11 session:

```sh
sudo install -Dm644 system/etc/X11/xorg.conf.d/30-touchpad.conf /etc/X11/xorg.conf.d/30-touchpad.conf
```

## Session components

The session starts through `~/.local/bin/dwm-start`. The dwm bar uses JetBrains Mono for text and Symbols Nerd Font for icons. The session also uses JetBrainsMono Nerd Font Mono, Dunst, picom, feh, setxkbmap, udiskie, xss-lock, XDG desktop portals (`home/.config/xdg-desktop-portal/portals.conf` sets `default=gtk`), and cmd-polkit-agent with the `dwm-askpass` prompt, which needs `jq`. `dwm-start` also exports `DISPLAY`, `XAUTHORITY`, `PATH`, `XDG_*`, and the active `DWM_*` palette to DBus and `systemd --user` via `dbus-update-activation-environment --systemd`. `dwm-start`, `dwm-wallpaper` and `dwm-askpass` load the palette through `~/.local/lib/dwm/theme.sh`. The original setup uses cmd-polkit built from commit `b85a4cab9f42dbe92e21f648ccfb981f7a879aeb`. [cmd-polkit source](https://github.com/OmarCastro/cmd-polkit)

The media keys use wpctl, brightnessctl, dunstify, and playerctl. The screenshot shortcuts run `dwm-screenshot area` or `dwm-screenshot full`, which uses maim, xclip and notify-send.

## Keyboard and mouse shortcuts

`Alt` is the dwm modifier key.

### Session and applications

| Shortcut | Action |
| --- | --- |
| `Alt+Shift+Enter` | Open a terminal (st) |
| `Alt+P` | Open the launcher (dmenu) |
| `Alt+Shift+C` | Close the focused window |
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

## Shell

The shell setup uses Zsh with Oh My Zsh, the Powerlevel10k theme, the bundled `git` plugin, and zsh-syntax-highlighting sourced from `~/zsh-syntax-highlighting/`. The shell and prompt settings are in `home/.zshrc` and `home/.p10k.zsh`. Install these components before copying the files, because the Oh My Zsh installer replaces an existing `~/.zshrc`:

```sh
sudo dnf install zsh git curl
sh -c "$(curl -fsSL https://raw.githubusercontent.com/ohmyzsh/ohmyzsh/master/tools/install.sh)"
git clone --depth=1 https://github.com/romkatv/powerlevel10k.git ~/.oh-my-zsh/custom/themes/powerlevel10k
git clone --depth=1 https://github.com/zsh-users/zsh-syntax-highlighting.git ~/zsh-syntax-highlighting
```

The configuration also loads NVM and the system command-not-found handler when available. It adds `~/.local/bin` to `PATH`.

## File manager

Yazi is configured in `home/.config/yazi/` (`yazi.toml`, `theme.toml`, and `init.lua`). `theme.toml` matches the Powerlevel10k separators and status bar colors, while `init.lua` renders space indicator padding at full cell height without interfering with glyph padding if customized.

`yazi.toml` opens images with `feh` and PDFs with `zathura` (configured in `home/.config/zathura/zathurarc`). `home/.config/mimeapps.list` sets the default MIME handlers (`yazi.desktop` for `inode/directory`, `feh.desktop` via `home/.local/share/applications/feh.desktop` for images, and `org.pwmt.zathura-pdf-poppler.desktop` for PDFs), while `home/.local/share/applications/yazi.desktop` launches `st -e yazi %f` for directories (`home/suckless/yazi-fm1/` and `home/.local/share/dbus-1/services/org.freedesktop.FileManager1.service` handle DBus `ShowItems` requests so Yazi opens directly on the target file). Inline image and PDF previews render in `st` via SIXEL (PDF previews use `pdftoppm` from `poppler-utils`; archive and JSON previews use `7z` and `jq`). Optional search and jump actions (`z`, `Z`, `s`, `S`) use `fzf`, `zoxide`, `fd-find`, and `ripgrep`.

## Wallpaper

At login, dwm-start picks a random theme and displays its wallpaper with feh. Periodic switching (`dwm-wallpaper loop`, every 15 minutes or `WALLPAPER_INTERVAL` seconds) is commented out in `dwm-start` and can be re-enabled there or run manually. Each switch recolors the dwm bar and borders, Dunst (through `dwm-theme-dunst`), the password prompt, and open st terminals (through `dwm-theme-st`); new dmenu and st windows use the new colors. A theme file supplies the terminal ANSI palette as `ST_0` through `ST_15`. The `.theme` file is the only place where the colors are written down: dwm, dmenu, dwm-calendar, st and the greeter read it through `home/suckless/theme.h`, and the shell scripts through `~/.local/lib/dwm/theme.sh`. `dwm-wallpaper` only writes the name of the theme to the `_DWM_PALETTE` root property, so that dwm reads the file again, and `theme.h` holds the one fallback palette used when no theme can be read. This requires `xprop`. If the wallpaper cannot be set, the previous theme stays current. `dwm-start` applies the login theme with the same command.

Run `dwm-wallpaper` to switch immediately, or `dwm-wallpaper pastel-indigo` to pick a theme. To add one, put `name.png` and `name.theme` in `~/.local/share/backgrounds/`, using an existing `.theme` file as a template.

`home/suckless/dwm-calendar/` is a month calendar built with `drw.c` that drops down below the bar in the current theme colors. Left and right arrows (or the scroll wheel) change the month, up and down change the year, `Home` returns to today, and `Escape`, `q` or a click outside closes it.

## Greeter

`home/suckless/dwm-greeter/` is a pure-C `greetd` greeter built with `dwm`'s `drw.c`. It renders a top status bar (`hostname`, battery, XKB layout, clock) and a filterable bottom dropdown menu covering discovered X11/Wayland sessions, custom commands, user/theme selection, and `reboot`/`poweroff`, with invisible password entry and a `--preview` mode. The greetd client is in `greetd.c`, session discovery and start commands are in `session.c`, and the interface is in `dwm-greeter.c`. The greeter takes its colors from the `.theme` file of each background; `GREETER_ERROR` sets the error text color and defaults to `#f38ba8`, which suits dark themes.

To run it with `greetd`, install `dwm-greeter` and `dwm-xinit` (`sudo make -C ~/suckless/dwm-greeter install`; `dwm-xinit` avoids `startx` SELinux domain transitions under `greetd`), copy `.png`/`.theme` backgrounds to `/usr/local/share/dwm-greeter/backgrounds/` (and JetBrains Mono and Symbols Nerd Font to `/usr/local/share/fonts/`), and configure `/etc/greetd/config.toml` with `command = "/usr/local/bin/dwm-xinit /usr/local/bin/dwm-greeter"`.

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
