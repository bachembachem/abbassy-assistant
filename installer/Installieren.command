#!/bin/bash
# Installiert Abbassy Assistant und Abbassy Connector für den aktuellen Benutzer (ohne Administrator-Passwort).
cd "$(dirname "$0")" || exit 1

VST3_DIR="$HOME/Library/Audio/Plug-Ins/VST3"
AU_DIR="$HOME/Library/Audio/Plug-Ins/Components"

echo "Abbassy wird installiert ..."
mkdir -p "$VST3_DIR" "$AU_DIR"

for NAME in "Abbassy Assistant" "Abbassy Connector"; do
  rm -rf "$VST3_DIR/$NAME.vst3" "$AU_DIR/$NAME.component"
  cp -R "$NAME.vst3" "$VST3_DIR/"
  cp -R "$NAME.component" "$AU_DIR/"
  # Apple markiert heruntergeladene Dateien als "unbekannt". Das entfernen wir, sonst lädt FL Studio das Plugin nicht.
  xattr -dr com.apple.quarantine "$VST3_DIR/$NAME.vst3" 2>/dev/null
  xattr -dr com.apple.quarantine "$AU_DIR/$NAME.component" 2>/dev/null
done
xattr -dr com.apple.quarantine "Abbassy Assistant.app" 2>/dev/null

echo ""
echo "Fertig. Starte jetzt FL Studio und scanne die Plugins neu:"
echo "  Options > Manage plugins > Find installed plugins"
echo ""
echo "Danach:"
echo "  - 'Abbassy Connector' auf JEDE Spur oder Gruppe im Mixer (Rolle wählen, z. B. Stimme, Bass, Tabla)"
echo "  - 'Abbassy Assistant' nur auf den MASTER"
echo ""
read -n 1 -s -r -p "Taste drücken zum Beenden ..."
