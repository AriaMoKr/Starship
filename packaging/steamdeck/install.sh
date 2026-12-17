#!/bin/bash
# Starship: Co-op Unleashed - Star Fox 64 two-player campaign co-op, modded by RionRage
# Installer for Steam Deck (Desktop Mode) and other Linux PCs with Steam.
# Runs the Windows build of the game through Proton, the same way Steam runs Windows games.

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
DEST="$HOME/Games/Starship-Coop"
TITLE="Starship: Co-op Unleashed Setup"
VERSION="$(cat "$HERE/VERSION" 2>/dev/null)"

has_zenity() { command -v zenity >/dev/null 2>&1 && [ -n "$DISPLAY$WAYLAND_DISPLAY" ]; }
say()  { if has_zenity; then zenity --info --title="$TITLE" --width=440 --text="$1" 2>/dev/null; else echo -e "\n$1\n"; fi; }
fail() { if has_zenity; then zenity --error --title="$TITLE" --width=440 --text="$1" 2>/dev/null; else echo -e "\nERROR: $1\n"; fi; exit 1; }
ask()  {
    if has_zenity; then zenity --question --title="$TITLE" --width=440 --text="$1" 2>/dev/null
    else read -r -p "$1 [y/N] " a; [[ "$a" == [yY]* ]]; fi
}

[ -f "$HERE/game/Starship.exe" ] || fail "The game files weren't found next to this script.\nUnzip the whole download first, then run install.sh from the unzipped folder."

ask "Install Starship: Co-op Unleashed v$VERSION (modded by RionRage) to\n$DEST ?\n\nUpdating? Your settings, saves and game data are kept." || exit 0

# Don't install over a running copy
if pgrep -f "$DEST/Starship.exe" >/dev/null 2>&1; then
    fail "The game is running. Close it, then run the installer again."
fi

mkdir -p "$DEST" || fail "Couldn't create $DEST"
# Game files; the player's own settings, saves and game data are never overwritten
for f in "$HERE"/game/* ; do
    name="$(basename "$f")"
    case "$name" in
        starship.cfg.json|default.sav|sf64.o2r|baserom.z64|imgui.ini)
            [ -e "$DEST/$name" ] || cp -r "$f" "$DEST/" ;;
        *)  cp -r "$f" "$DEST/" || fail "Copying $name failed." ;;
    esac
done
cp "$HERE/uninstall.sh" "$HERE/steam_shortcut.py" "$DEST/" 2>/dev/null

# The game needs data from your own Star Fox 64 ROM. A ROM given here is set up automatically on first launch.
if [ ! -e "$DEST/sf64.o2r" ] && [ ! -e "$DEST/baserom.z64" ]; then
    rom=""
    # A ROM (or sf64.o2r copied from a PC install) sitting next to this script is used automatically
    for c in "$HERE"/sf64.o2r "$HERE"/*.z64 "$HERE"/*.Z64; do [ -e "$c" ] && { rom="$c"; break; }; done
    if [ -z "$rom" ] && has_zenity && ask "Select your Star Fox 64 ROM (.z64) now?\n\nThe game then sets itself up on its first launch, so you don't need a mouse in Game Mode.\n(You can also pick sf64.o2r from a PC install.)"; then
        rom="$(zenity --file-selection --title="Select your Star Fox 64 ROM (.z64) or sf64.o2r" \
                --file-filter="Star Fox 64 ROM or game data | *.z64 *.Z64 sf64.o2r" --file-filter="All files | *" 2>/dev/null)"
    fi
    if [ -n "$rom" ]; then
        case "$rom" in
            *.o2r) cp "$rom" "$DEST/sf64.o2r" ;;
            *)     cp "$rom" "$DEST/baserom.z64" ;;
        esac
    fi
fi

# Add to Steam
steam_note="Open Steam, find \"Starship: Co-op Unleashed\" under Non-Steam games and play."
if ask "Installed!\n\nAdd \"Starship: Co-op Unleashed\" to your Steam library, set to run with Proton?\n\nThen you can play it from Game Mode with Steam Input for both controllers.\n(Steam closes for a moment while it's added.)"; then
    if ! command -v python3 >/dev/null 2>&1; then
        say "python3 wasn't found, so the game couldn't be added automatically.\n\nIn Steam: Add a Game > Add a Non-Steam Game > browse to\n$DEST/Starship.exe\nthen in its Properties > Compatibility, tick \"Force the use of a specific Steam Play compatibility tool\"."
    else
        was_running=0
        if pgrep -x steam >/dev/null 2>&1 || pgrep -x steamwebhelper >/dev/null 2>&1; then
            was_running=1
            steam -shutdown >/dev/null 2>&1 &
            for i in $(seq 1 60); do
                pgrep -x steam >/dev/null 2>&1 || break
                sleep 1
            done
            sleep 2
        fi
        if pgrep -x steam >/dev/null 2>&1; then
            say "Steam didn't close, so the game wasn't added. Close Steam yourself and run install.sh again."
        elif out="$(python3 "$HERE/steam_shortcut.py" add "$DEST" 2>&1)"; then
            echo "$out"
            steam_note="It's in your Steam library under Non-Steam games, set to run with Proton."
        else
            say "Adding to Steam failed:\n$out"
        fi
        if [ "$was_running" = 1 ]; then
            (nohup steam >/dev/null 2>&1 &)
        fi
    fi
fi

say "All done. Have fun!\n\n$steam_note\n\nThe first launch sets up the game data from your ROM (this takes a minute).\nCo-op settings: press F1 in game (or use the Steam Deck's touchscreen) and open the Co-op menu.\n\nTo uninstall later, run uninstall.sh in $DEST"
