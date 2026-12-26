#!/bin/sh
# Starts the game from its own folder, where it keeps its settings, saves and game data
cd "$(dirname "$0")" || exit 1
SHIP_HOME="$PWD" exec ./starship.appimage "$@"
