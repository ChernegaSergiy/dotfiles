# dwm setup for Fedora

The `home/` directory mirrors the layout of your home directory. Each component in `home/suckless/` includes its source code and the `config.h` used to build it. The dwm build includes an XEmbed system tray. The static and live wallpapers are in `home/.local/share/backgrounds/`.

## Screenshots

| Desktop | Wallpaper |
| :---: | :---: |
| ![Tiled terminals in dwm](docs/screenshots/00-desktop.png) | ![Static wallpaper and status bar](docs/screenshots/01-wallpaper.png) |
| **Fastfetch** | **Launcher** |
| ![fastfetch in a floating st terminal](docs/screenshots/02-fastfetch.png) | ![dmenu and a Dunst notification](docs/screenshots/03-launcher.png) |

## Restore the setup

For a new account, copy the contents of `home/` into your home directory, preserving executable permissions. For an existing account, compare the files before copying them. To build the programs, you need a C compiler, make, and the X11 development headers specified in each component’s `config.mk`.

```sh
make -C ~/suckless/dwm
install -m 755 ~/suckless/dwm/dwm ~/.local/bin/dwm-tray
for app in dmenu st slstatus; do
    make -C "$HOME/suckless/$app" PREFIX="$HOME/.local" install || break
done
make -C ~/suckless/slock
sudo make -C ~/suckless/slock install
```

Install `system/usr/share/xsessions/dwm.desktop` in `/usr/share/xsessions/` to register the session with your display manager. The entry launches `~/.local/bin/dwm-start` from the home directory of the user signing in. Check that the network interface and battery names in `slstatus/config.h` match your hardware.

To enable natural scrolling and tap-to-click for touchpads in X11, run the following from the repository root and start a new X11 session:

```sh
sudo install -Dm644 system/etc/X11/xorg.conf.d/30-touchpad.conf /etc/X11/xorg.conf.d/30-touchpad.conf
```

## Session components

The session starts through `~/.local/bin/dwm-start`. It uses JetBrainsMono Nerd Font Mono, Dunst, picom, feh, setxkbmap, udiskie, xss-lock, XDG desktop portals, and cmd-polkit-agent. The original setup uses cmd-polkit built from commit `b85a4cab9f42dbe92e21f648ccfb981f7a879aeb`. [cmd-polkit source](https://github.com/OmarCastro/cmd-polkit)

The media keys use wpctl, brightnessctl, dunstify, and playerctl. The screenshot shortcuts use maim and xclip.

## Shell

The shell setup uses Zsh with Oh My Zsh, the Powerlevel10k theme, the bundled `git` plugin, and zsh-syntax-highlighting sourced from `~/zsh-syntax-highlighting/`. The shell and prompt settings are in `home/.zshrc` and `home/.p10k.zsh`. Install these components before copying the files, because the Oh My Zsh installer replaces an existing `~/.zshrc`:

```sh
sudo dnf install zsh git curl
sh -c "$(curl -fsSL https://raw.githubusercontent.com/ohmyzsh/ohmyzsh/master/tools/install.sh)"
git clone --depth=1 https://github.com/romkatv/powerlevel10k.git ~/.oh-my-zsh/custom/themes/powerlevel10k
git clone --depth=1 https://github.com/zsh-users/zsh-syntax-highlighting.git ~/zsh-syntax-highlighting
```

The configuration also loads NVM and the system command-not-found handler when available. It adds `~/.local/bin` to `PATH`.

## Wallpapers

The `dwm-live-wallpaper` script plays `summer-harbor.mp4` on X11 using GTK 3 and GStreamer. It requires the system Python installation with PyGObject and Cairo, the ximagesink plugin, and an MPEG-4 decoder. The session uses `summer-harbor.png` as its static background.

The repository includes the scene layers, rendering scripts, and source clip at `home/.local/share/backgrounds/harbor-scene/assets/harbor-source.mp4`. After restoring the files, run `python3 ~/.local/share/backgrounds/harbor-scene/render.py` to render the wallpaper again. The renderer requires NumPy, OpenCV, and FFmpeg.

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
