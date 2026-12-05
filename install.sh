#!/bin/bash
# Installs Psy MIDI Gen (VST3 + AU for Ableton, plus the Mac app) for the current user.
set -e
URL="https://github.com/subracemoty-create/psy-midi-gen/releases/download/mac-latest/PsyMidiGen-mac.zip"
NAME="Psy MIDI Gen"
TMP="$(mktemp -d)"
echo "Downloading $NAME..."
curl -fL --progress-bar "$URL" -o "$TMP/p.zip"
ditto -x -k "$TMP/p.zip" "$TMP/x"

VST3="$HOME/Library/Audio/Plug-Ins/VST3"
AU="$HOME/Library/Audio/Plug-Ins/Components"
APPS="$HOME/Applications"
mkdir -p "$VST3" "$AU" "$APPS"
rm -rf "$VST3/$NAME.vst3" "$AU/$NAME.component" "$APPS/$NAME.app"
cp -R "$TMP/x/$NAME.vst3" "$VST3/"
cp -R "$TMP/x/$NAME.component" "$AU/"
cp -R "$TMP/x/$NAME.app" "$APPS/"
xattr -dr com.apple.quarantine "$VST3/$NAME.vst3" "$AU/$NAME.component" "$APPS/$NAME.app" 2>/dev/null || true
killall -9 AudioComponentRegistrar 2>/dev/null || true
rm -rf "$TMP"
echo ""
echo "Installed:"
echo "  VST3 -> $VST3/$NAME.vst3"
echo "  AU   -> $AU/$NAME.component"
echo "  App  -> $APPS/$NAME.app"
echo "Now in Ableton: Settings > Plug-Ins > Rescan."
