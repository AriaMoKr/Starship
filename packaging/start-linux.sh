#!/bin/sh
# Starts the game from its own folder, where it keeps its settings, saves and game data
cd "$(dirname "$0")" || exit 1
# AppImages need FUSE 2, which many systems don't have any more. Without it, this one unpacks itself at every start
PATH="$PATH:/sbin:/usr/sbin" ldconfig -p 2>/dev/null | grep -q 'libfuse\.so\.2 .*x86-64' || export APPIMAGE_EXTRACT_AND_RUN=1
SHIP_HOME="$PWD" exec ./starship.appimage "$@"
