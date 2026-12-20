#!/bin/bash
# Removes Starship: Co-op Unleashed installed by install.sh
DEST="$HOME/Games/Starship-Coop"
TITLE="Uninstall Starship: Co-op Unleashed"
has_zenity() { command -v zenity >/dev/null 2>&1 && [ -n "$DISPLAY$WAYLAND_DISPLAY" ]; }
ask() {
    if has_zenity; then zenity --question --title="$TITLE" --width=440 --text="$1" 2>/dev/null
    else read -r -p "$1 [y/N] " a; [[ "$a" == [yY]* ]]; fi
}
say() { if has_zenity; then zenity --info --title="$TITLE" --width=440 --text="$1" 2>/dev/null; else echo -e "\n$1\n"; fi; }

[ -d "$DEST" ] || { say "Nothing to remove: $DEST doesn't exist."; exit 0; }
ask "Remove Starship: Co-op Unleashed from\n$DEST ?" || exit 0
pgrep -f "$DEST/Starship.exe" >/dev/null 2>&1 && { say "Close the game first, then run this again."; exit 1; }

if [ -f "$DEST/steam_shortcut.py" ] && command -v python3 >/dev/null 2>&1 && ask "Also remove it from your Steam library? (Steam closes for a moment.)"; then
    was_running=0
    if pgrep -x steam >/dev/null 2>&1; then
        was_running=1
        steam -shutdown >/dev/null 2>&1 &
        for i in $(seq 1 60); do pgrep -x steam >/dev/null 2>&1 || break; sleep 1; done
        sleep 2
    fi
    pgrep -x steam >/dev/null 2>&1 || python3 "$DEST/steam_shortcut.py" remove "$DEST"
    [ "$was_running" = 1 ] && (nohup steam >/dev/null 2>&1 &)
fi

# Closing a dialog counts as No, so deleting the player's own files takes a clear Yes to a second question
if ask "Keep your saves, settings and extracted game data (so a reinstall picks up where you left off)?" ||
    ! ask "Delete your saves, settings, ROM copy and extracted game data for good?"; then
    find "$DEST" -mindepth 1 -maxdepth 1 \
        ! -name starship.cfg.json ! -name default.sav ! -name sf64.o2r ! -name baserom.z64 ! -name imgui.ini ! -name mods \
        -exec rm -rf {} +
    say "Removed. Your saves and settings are still in $DEST"
else
    rm -rf "$DEST"
    say "Removed."
fi
