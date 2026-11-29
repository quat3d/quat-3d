#!/usr/bin/env bash
# Adds this unpacked quat-3d to your desktop's application menu (#236):
# a quat-3d.desktop entry in ~/.local/share/applications that runs ./game
# from this directory, and the quat-3d icon in ~/.local/share/icons/hicolor.
# Run it again after moving the directory. Nothing outside your home changes.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
data="${XDG_DATA_HOME:-$HOME/.local/share}"
mkdir -p "$data/applications"
cp -R "$here/share/icons" "$data/"
# Exec: the absolute path, quoted for the desktop entry format.
exec_path=$(printf '%s' "$here/game" | sed 's/["`$\\]/\\&/g')
{ sed '/^Exec=/d' "$here/share/applications/quat-3d.desktop"
  printf 'Exec="%s"\n' "$exec_path"; } > "$data/applications/quat-3d.desktop"
command -v update-desktop-database > /dev/null && update-desktop-database "$data/applications" || true
command -v gtk-update-icon-cache > /dev/null && gtk-update-icon-cache -q "$data/icons/hicolor" || true
echo "installed $data/applications/quat-3d.desktop"
