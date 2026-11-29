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
# Exec: the packaged entry names the executable (relative to this folder);
# the menu entry gets its absolute path, quoted for the desktop entry format.
entry="$here/share/applications/quat-3d.desktop"
exe=$(awk '/^Exec=/ { sub(/^Exec=/, ""); print; exit }' "$entry")
[ -n "$exe" ] && [ -x "$here/$exe" ] || { echo "no executable '$exe' next to $0" >&2; exit 1; }
exec_path=$(printf '%s' "$here/$exe" | sed 's/["`$\\]/\\&/g')
{ sed '/^Exec=/d' "$entry"
  printf 'Exec="%s"\n' "$exec_path"; } > "$data/applications/quat-3d.desktop"
command -v update-desktop-database > /dev/null && update-desktop-database "$data/applications" || true
command -v gtk-update-icon-cache > /dev/null && gtk-update-icon-cache -q "$data/icons/hicolor" 2>/dev/null || true
echo "installed $data/applications/quat-3d.desktop"
