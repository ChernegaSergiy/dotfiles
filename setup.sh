#!/bin/sh
# setup.sh : prepare a Debian 13 machine (such as an Amp orb) to capture the
# dotfiles README screenshots with run-all.sh.
#
# Creates the user serhii with the dotfiles installed, builds the suckless
# programs, and puts the harness files in /opt/screenshot-harness:
#   dwm-greeter   greeter that reads the battery from /tmp/fakesys
#   localbin/     what /usr/local/bin holds inside the session
#   fakebin/      wpctl stand-in for the volume notification
#   os-release    Fedora os-release mounted inside the session
#   picom.conf    the dotfiles picom.conf with vsync off (Xvfb has none)
#
# Environment:
#   REPO    dotfiles repository (default: ChernegaSergiy/dotfiles on GitHub)
#   BRANCH  branch to install (default: feature/pastel-anime-wallpapers)
set -e
D=$(cd "$(dirname "$0")" && pwd)
H=/opt/screenshot-harness
REPO=${REPO:-https://github.com/ChernegaSergiy/dotfiles.git}
BRANCH=${BRANCH:-feature/pastel-anime-wallpapers}
DL=/tmp/screenshot-harness-dl

# packages
sudo apt-get update -q
sudo DEBIAN_FRONTEND=noninteractive apt-get install -y -q \
    zsh picom zathura zathura-pdf-poppler feh dunst libnotify-bin groff \
    ghostscript faketime libxinerama-dev libharfbuzz-dev libimlib2-dev \
    libxft-dev libx11-dev libglib2.0-dev x11-utils x11-xserver-utils \
    x11-xkb-utils xvfb xdotool imagemagick fonts-noto-core file unzip curl \
    git make gcc pkg-config mesa-utils libgl1-mesa-dri bc locales dbus-x11

sudo sed -i 's/^# *en_US.UTF-8/en_US.UTF-8/' /etc/locale.gen
sudo locale-gen
grep -q ' fedora$' /etc/hosts || echo '127.0.1.1 fedora' | sudo tee -a /etc/hosts >/dev/null

# yazi, Firefox, a fastfetch built with libelf (for the terminal font), fonts
mkdir -p "$DL" && cd "$DL"
gh=https://github.com
curl -sL -o yazi.zip $gh/sxyazi/yazi/releases/latest/download/yazi-x86_64-unknown-linux-gnu.zip
curl -sL -o ff.tgz $gh/fastfetch-cli/fastfetch/releases/latest/download/fastfetch-linux-amd64.tar.gz
curl -sL -o firefox.tar.xz 'https://download.mozilla.org/?product=firefox-latest-ssl&os=linux64&lang=en-US'
curl -sL -o jb.tar.xz $gh/ryanoasis/nerd-fonts/releases/latest/download/JetBrainsMono.tar.xz
curl -sL -o sym.tar.xz $gh/ryanoasis/nerd-fonts/releases/latest/download/NerdFontsSymbolsOnly.tar.xz
curl -sL -o jbm.zip $gh/JetBrains/JetBrainsMono/releases/download/v2.304/JetBrainsMono-2.304.zip
curl -sL -o adw.tar.xz https://download.gnome.org/sources/adwaita-fonts/49/adwaita-fonts-49.0.tar.xz
unzip -qo yazi.zip
tar -xzf ff.tgz
tar -xf firefox.tar.xz
tar -xf jb.tar.xz --wildcards 'JetBrainsMonoNerdFontMono-*.ttf'
tar -xf sym.tar.xz --wildcards 'SymbolsNerdFont-Regular.ttf'
unzip -qo -j jbm.zip 'fonts/ttf/JetBrainsMono-*.ttf' -d jbm
tar -xf adw.tar.xz
sudo mkdir -p /usr/local/share/fonts/screenshot-harness
sudo cp JetBrainsMonoNerdFontMono-*.ttf SymbolsNerdFont-Regular.ttf jbm/*.ttf \
    adwaita-fonts-49.0/sans/*.ttf /usr/local/share/fonts/screenshot-harness/
sudo fc-cache -f
sudo rm -rf /opt/firefox && sudo mv firefox /opt/firefox

sudo mkdir -p $H/localbin $H/fakebin
sudo install -m 755 yazi-x86_64-unknown-linux-gnu/yazi yazi-x86_64-unknown-linux-gnu/ya \
    fastfetch-linux-amd64/usr/bin/fastfetch $H/localbin/
sudo ln -sfn /opt/firefox/firefox $H/localbin/firefox
sudo install -m 755 "$D/wpctl" $H/fakebin/wpctl
printf '%s\n' 'NAME="Fedora Linux"' 'ID=fedora' 'PRETTY_NAME="Fedora Linux"' \
    'ANSI_COLOR="0;38;2;60;110;180"' 'LOGO=fedora-logo-icon' \
    'HOME_URL="https://fedoraproject.org/"' | sudo tee $H/os-release >/dev/null

# session entries the greeter lists
sudo mkdir -p /usr/share/xsessions /usr/share/wayland-sessions
printf '%s\n' '[Desktop Entry]' 'Name=dwm' 'Comment=Dynamic window manager' \
    'Exec=/bin/sh -c "exec ~/.local/bin/dwm-start"' 'Type=XSession' |
    sudo tee /usr/share/xsessions/dwm.desktop >/dev/null
printf '%s\n' '[Desktop Entry]' 'Name=GNOME' 'Comment=This session logs you into GNOME' \
    'Exec=gnome-session' 'Type=Application' 'DesktopNames=GNOME' |
    sudo tee /usr/share/wayland-sessions/gnome.desktop >/dev/null

# the user, with the dotfiles home/ installed as the README says
id serhii >/dev/null 2>&1 || sudo useradd -m -s /usr/bin/zsh serhii
sudo -u serhii -H sh -s "$REPO" "$BRANCH" <<'EOF'
set -e
cd ~
[ -d dotfiles ] || git clone -q -b "$2" "$1" dotfiles
cp -a dotfiles/home/. ~/
[ -d .oh-my-zsh ] || git clone -q --depth 1 https://github.com/ohmyzsh/ohmyzsh.git .oh-my-zsh
p10k=.oh-my-zsh/custom/themes/powerlevel10k
[ -d $p10k ] || git clone -q --depth 1 https://github.com/romkatv/powerlevel10k.git $p10k
[ -d zsh-syntax-highlighting ] || git clone -q --depth 1 https://github.com/zsh-users/zsh-syntax-highlighting.git
# download gitstatusd now, so the first prompt does not say "fetching"
$p10k/gitstatus/install

cd ~/suckless
make -s -C dwm && install -m 755 dwm/dwm ~/.local/bin/dwm
for app in st dmenu yazi-fm1; do make -s -C $app PREFIX=$HOME/.local install; done
# slstatus reads network, CPU, RAM and battery from /tmp/fakesys
rm -rf /tmp/slfake && cp -r slstatus /tmp/slfake
sed -i 's|"/sys/|"/tmp/fakesys/sys/|g; s|"/proc/|"/tmp/fakesys/proc/|g' /tmp/slfake/components/*.c
make -s -C /tmp/slfake clean all && install -m 755 /tmp/slfake/slstatus ~/.local/bin/slstatus

# fastfetch: the modules of the earlier screenshot
mkdir -p ~/.config/fastfetch
cat > ~/.config/fastfetch/config.jsonc <<'JSON'
{
  "modules": [
    "title", "separator", "os", "shell", "display", "wm", "font",
    "terminal", "terminalfont", "break", "colors"
  ]
}
JSON

# Firefox: no first-run pages, no tabs in the title bar
prof=~/.mozilla/firefox/serhii.default-release
mkdir -p $prof
cat > $prof/user.js <<'JS'
user_pref("browser.aboutwelcome.enabled", false);
user_pref("browser.shell.checkDefaultBrowser", false);
user_pref("browser.startup.homepage_override.mstone", "ignore");
user_pref("startup.homepage_welcome_url", "");
user_pref("startup.homepage_welcome_url.additional", "");
user_pref("datareporting.policy.dataSubmissionPolicyBypassNotification", true);
user_pref("datareporting.policy.dataSubmissionEnabled", false);
user_pref("toolkit.telemetry.reportingpolicy.firstRun", false);
user_pref("trailhead.firstrun.didSeeAboutWelcome", true);
user_pref("browser.uitour.enabled", false);
user_pref("browser.translations.automaticallyPopup", false);
user_pref("browser.sessionstore.resume_from_crash", false);
user_pref("browser.urlbar.quicksuggest.enabled", false);
user_pref("app.update.auto", false);
user_pref("browser.tabs.inTitlebar", 0);
JS

# ~/.local/share as in the earlier yazi screenshot, and Serhii's own
# wallpapers next to the theme (placeholders; only pastel-indigo is previewed)
cd ~/.local/share
for d in app.crynta.terax applications baloo bash-completion claude \
    com.serhii.dual-boot-client containers cursor-agent dbus-1 \
    desktop-directories dev.lspanel.app doc evolution fish flatpak folks \
    fonts gh gnome-boxes gnome-remote-desktop gnome-settings-daemon \
    gnome-shell gnome-software goose gvfs-metadata hyprland \
    ibus-typing-booster icc icons kactivitymanagerd keyrings \
    keyrings.fedora_backup kilo klipper kwalletd licenses lspanel man mime \
    nautilus opencode opentui org.gnome.Ptyxis org.gnome.TextEditor pi-node \
    pki pnpm sounds systemd themes Trash zsh; do
    mkdir -p "$d"
done
cd backgrounds
for f in evening-tram lofi-girl vinnytsia-european-square vinnytsia-mirage; do
    [ -e $f.png ] || magick -size 1920x1080 plasma:steelblue-lavender $f.png
done
[ -e dwm-graphite.ppm ] || magick -size 1920x1080 'xc:#2b2f36' dwm-graphite.ppm
EOF

# greeter that reads the battery from /tmp/fakesys
rm -rf /tmp/gb && sudo cp -r /home/serhii/suckless/dwm-greeter /tmp/gb && sudo chown -R "$(id -u):$(id -g)" /tmp/gb
sed -i 's|/sys/class/power_supply/BAT0|/tmp/fakesys/sys/class/power_supply/BAT0|' /tmp/gb/dwm-greeter.c
make -s -C /tmp/gb clean all
sudo install -m 755 /tmp/gb/dwm-greeter $H/dwm-greeter

sudo sed 's/^vsync = true;/vsync = false;/' /home/serhii/.config/picom/picom.conf |
    sudo tee $H/picom.conf >/dev/null

echo "setup done; run $D/run-all.sh"
