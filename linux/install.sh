#!/bin/sh
# User install only. Startup alongside Codex is opt-in.
set -eu
case "${1-}" in
    ""|--with-codex) ;;
    *) echo "Usage: $0 [--with-codex]" >&2; exit 2 ;;
esac
cd "$(dirname "$0")"
base="$HOME/.local/share/kedu"
apps="$HOME/.local/share/applications"
bin="$HOME/.local/bin/kedu"
unit="$HOME/.config/systemd/user"
if [ -e "$bin" ] || [ -L "$bin" ]; then
    [ "$(readlink "$bin" || true)" = "$base/kedu" ] || {
        echo "$bin already exists. Install cancelled." >&2; exit 1
    }
fi
install -d "$base" "$apps" "$HOME/.local/bin"
install -m 644 desktop.py overlay.py paint.py reader.py sessions.py kedu.svg "$base/"
install -m 755 kedu "$base/kedu"
if [ ! -L "$bin" ]; then ln -s "$base/kedu" "$bin"; fi
cat > "$apps/io.github.ydflow.Kedu.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=刻度 Kedu
Comment=Codex 会话切换与长对话导航
Exec="$base/kedu"
Icon=$base/kedu.svg
Terminal=false
Categories=Utility;
StartupNotify=false
EOF
if [ "${1-}" = --with-codex ]; then
    install -d "$unit"
    install -m 644 systemd/kedu.path systemd/kedu.service "$unit/"
    systemctl --user daemon-reload
    systemctl --user enable --now kedu.path
    if [ -S "$HOME/.config/Codex/SingletonSocket" ]; then
        systemctl --user start kedu.service
    fi
fi
echo "Installed: $bin"
