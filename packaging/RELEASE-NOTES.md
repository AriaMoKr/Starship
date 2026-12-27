**Star Fox 64 co-op for PC: VR, split screen and 3D at the same time, up to 4 players on one PC. New: an app for the Quest 3 itself, which also puts the game into your own room (AR).**

This is the first release of this fork. It's RionRage's Co-op Unleashed v1.0 with many fixes and a few new things. It isn't a release of RionRage or HarbourMasters.

> **You need your own Star Fox 64 ROM** (US 1.0 or 1.1, `.z64`). No game files are included.

## Which download?

| For | File | What you get |
|---|---|---|
| Windows 10/11 | `…-Windows.zip` | 1 to 4 players, one of them in VR if you like |
| Linux | `…-Linux.tar.gz` | 1 to 4 players, without VR |
| Quest 3, without a PC | `…-Quest3.apk` | 1 player, in VR or in your own room |

## New compared with v1.0

- **An app for the Quest 3**, without a PC. In your own room you fly through Corneria as a miniature on your table, the fight with its boss included; everything else plays in a 3D window.
- **Enemies and hazards hit every player**, not only Player 1, and every player's final hits and extra lives count.
- **Two crashes are fixed:** at Macbeth's boss, and a rare one in split screen.
- **VR starts without SteamVR too**, for example with a Quest over Link, and the menus in the headset work. Hold the left stick down for half a second to open the menu.
- **Your settings are safe**, even if the PC goes off while they're being saved.
- **Folder names with letters like ü or Ł** no longer keep the game from starting or from finding your ROM.

[CHANGELOG.md](https://github.com/AriaMoKr/Starship/blob/main/CHANGELOG.md) has the whole list.

## Installing

**Windows:** Unpack the zip into a folder of its own and start `Starship.exe`. Windows may warn that it doesn't know the program, because it isn't signed: click "More info", then "Run anyway". The game then asks for your ROM and sets itself up, which takes about a minute.

**Linux:** Unpack the archive, start `start.sh` and choose your ROM. It needs a system with glibc 2.39 or newer, such as Ubuntu 24.04, Debian 13 or later ones.

**Quest 3:** The headset needs developer mode. Install the app with `adb install -r Starship-Co-op-v1.1-Quest3.apk`, start it once, and copy `sf64.o2r` to it. The PC version makes that file from your ROM. The steps are in [android/README.md](https://github.com/AriaMoKr/Starship/blob/main/android/README.md#installing).

**Updating later:** unpack the new version over the old one. Settings, saves and game data stay.

## Good to know

- Tested on Windows 11 and on a Quest 3, there also with the PC version over Link. Other headsets haven't been tried.
- The Linux version is new. So far it has only run on a test system without a real graphics card, so please say how it goes on yours.
- The game writes a log into the `logs` folder beside it. It helps to find out what went wrong.
