#!/bin/bash
# Installiert Abbassy Assistant für den aktuellen Benutzer (ohne Administrator-Passwort).
cd "$(dirname "$0")" || exit 1

VST3_DIR="$HOME/Library/Audio/Plug-Ins/VST3"
AU_DIR="$HOME/Library/Audio/Plug-Ins/Components"

echo "Abbassy Assistant wird installiert ..."
mkdir -p "$VST3_DIR" "$AU_DIR"

rm -rf "$VST3_DIR/Abbassy Assistant.vst3" "$AU_DIR/Abbassy Assistant.component"
cp -R "Abbassy Assistant.vst3" "$VST3_DIR/"
cp -R "Abbassy Assistant.component" "$AU_DIR/"

# Apple markiert heruntergeladene Dateien als "unbekannt". Das entfernen wir, sonst lädt FL Studio das Plugin nicht.
xattr -dr com.apple.quarantine "$VST3_DIR/Abbassy Assistant.vst3" 2>/dev/null
xattr -dr com.apple.quarantine "$AU_DIR/Abbassy Assistant.component" 2>/dev/null
xattr -dr com.apple.quarantine "Abbassy Assistant.app" 2>/dev/null

echo ""
echo "Fertig. Starte jetzt FL Studio und scanne die Plugins neu:"
echo "  Options > Manage plugins > Find installed plugins"
echo "Danach findest du 'Abbassy Assistant' unter den Effekten (auf einen Mixer-Slot, am besten auf den Master)."
echo ""
read -n 1 -s -r -p "Taste drücken zum Beenden ..."
