#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PREFIX="${HOME}/.local"
BIN_DIR="${PREFIX}/bin"
APP_DIR="${PREFIX}/share/chazaride"
DESKTOP_DIR="${PREFIX}/share/applications"
ICON_DIR="${PREFIX}/share/icons/hicolor/scalable/apps"

mkdir -p "$BIN_DIR" "$APP_DIR" "$DESKTOP_DIR" "$ICON_DIR"

cp "$SCRIPT_DIR/ChazarIDE" "$APP_DIR/ChazarIDE"
chmod +x "$APP_DIR/ChazarIDE"

if [ -f "$SCRIPT_DIR/ChazarIDEV1.svg" ]; then
    cp "$SCRIPT_DIR/ChazarIDEV1.svg" "$ICON_DIR/chazaride.svg"
fi

ln -sf "$APP_DIR/ChazarIDE" "$BIN_DIR/chazaride"

cat > "$DESKTOP_DIR/chazaride.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=ChazarIDE
Comment=IDE ligero con analisis lexico, sintactico y semantico para Python
Exec=${APP_DIR}/ChazarIDE
Icon=chazaride
Terminal=false
Categories=Development;IDE;
EOF

echo "ChazarIDE instalado correctamente en ${APP_DIR}"
echo "Puedes ejecutarlo desde tu menu de aplicaciones o con: chazaride"
