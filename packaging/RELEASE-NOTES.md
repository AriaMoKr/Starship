**SF64 co-op for PC and Android: VR, split screen and 3D at the same time, up to 4 players, on one PC or each at a device of their own. There's also an app for the Quest 3 itself, which puts the game into your own room (AR), and a tablet can show that live.**

This is RionRage's Co-op Unleashed v1.0 with many fixes and some new things. It isn't a release of RionRage or HarbourMasters.

> **You need your own SF64 ROM** (US 1.0 or 1.1, `.z64`). No game files are included.

## Which download?

| For | File | What you get |
|---|---|---|
| Windows 10/11 | `Starship-Co-op-…-Windows.zip` | 1 to 4 players, on one PC or over the home network, one of them in VR if you like |
| Linux | `Starship-Co-op-…-Linux.tar.gz` | 1 to 4 players, on one PC or over the home network, without VR |
| **New:** an Android phone or tablet | `Starship-Co-op-…-Android.apk` | 1 player, with a gamepad or by touch, also together with friends in the home network |
| Quest 3, without a PC | `Starship-Co-op-…-Quest3.apk` | 1 player, in VR or in your own room, also together with friends in the home network |
| Optional, beside a Quest 3: an Android tablet or phone | `Starship-Live-View-…-Android.apk`, and `Starship-Live-View-markers.pdf` to print | Not the game itself: it shows your table with the miniature live, and takes photos and videos |

## New in v1.5

**The game on Android phones and tablets,** without a PC and without a headset. The app reads your ROM on the device itself, so there's nothing to prepare.

- **With a gamepad or by touch:** the left thumb steers, the right one has the laser, bomb, boost and brake, and a short tap on "Roll" does a barrel roll. When you use a gamepad, the buttons on the screen go.
- **Together with friends:** a phone or tablet can join a game in your home network, with PCs, other phones or a Quest 3, or be the one that waits.
- **You can stop at any time:** the game waits when you go to another app, and "Keep this moment" in the menu remembers where you are until you quit.

It's new, so how well it runs on your device is for you to find out. When it's too slow, the resolution goes down by itself.

Also new:

- **The first start is much shorter:** reading your ROM takes about a quarter of the time.
- **Co-op: Players 2 to 4 get what only Player 1 had:** the arrows that show where the boss is and where the way goes on, targets that dodge their lock-on, rocks and bubbles that come up around them, and much more.
- **Co-op: the heat on Solar wears down every ship,** each by how low it flies. The ships share it, because everybody needs silver rings now.
- **Post effects work without anti-aliasing, too,** and in versus mode for all players.
- **Training together:** everybody hears the pick-ups, lock-ons and alarms.

Whoever plays together needs v1.5 on all devices.

## New in v1.4

**Play together in the home network, everybody at a device of their own.** Each of you sees only your own view, on the whole screen, and hears the game from your own ship.

1. One player waits: in the menu (F1 on a PC), Co-op > Play over the network > **Wait for friends**. Whoever wears a headset has to be this one. In the apps, "Play over the network" is in the menu's top row.
2. The others choose **Look for a friend's game** in the same menu and join.
3. The first player presses **Start together**.

Up to four devices, all with the same version of the game and with game data from the same version of the ROM. The first player's settings, cheats and save file count for everybody. In a normal home network the buttons answer as quickly as when you play alone. If nobody finds the game that waits, a firewall is the usual reason: [README.md](https://github.com/AriaMoKr/Starship/blob/main/README.md#playing-over-the-network) tells what to do, and all the rest.

## New compared with RionRage's v1.0

- **An app for the Quest 3**, without a PC. In your own room, Corneria with its boss and Meteo are miniatures on your table; everything else plays in a 3D window. For pictures, Y stops the game exactly as it is.
- **Starship Live View, an optional app for a tablet beside the Quest 3:** others see your table through it, with the miniature on it, and take photos and videos of you, your room and the game in one picture, with the game's sound. A hand in front of the miniature stays in front of it.
- **Enemies and hazards hit every player**, not only Player 1, and every player's final hits and extra lives count.
- **Two crashes are fixed:** at Macbeth's boss, and a rare one in split screen.
- **VR starts without SteamVR too**, for example with a Quest over Link, and the menus in the headset work. Hold the left stick down for half a second to open the menu.
- **Windows: Xbox controllers that stayed silent on some PCs work.**
- **Your settings are safe**, even if the PC goes off while they're being saved.
- **Folder names with letters like ü or Ł** no longer keep the game from starting or from finding your ROM.

[CHANGELOG.md](https://github.com/AriaMoKr/Starship/blob/main/CHANGELOG.md) has the whole list.

## Installing

**Windows:** Unpack the zip into a folder of its own and start `Starship.exe`. Windows may warn that it doesn't know the program, because it isn't signed: click "More info", then "Run anyway". The game then asks for your ROM and sets itself up, which takes less than a minute.

**Linux:** Unpack the archive, start `start.sh` and choose your ROM. It needs a system with glibc 2.39 or newer, such as Ubuntu 24.04, Debian 13 or later ones.

**Android phone or tablet:** It needs Android 10 or newer and a 64-bit ARM processor. Open `Starship-Co-op-v1.5-Android.apk` on the device and allow the installation. Copy your ROM to the device, start the app and press "Choose your ROM". More is in [android/README.md](https://github.com/AriaMoKr/Starship/blob/main/android/README.md#on-a-phone-or-tablet).

**Quest 3:** The headset needs developer mode. Install the app with `adb install -r Starship-Co-op-v1.5-Quest3.apk`, start it once, and copy `sf64.o2r` to it. The PC version makes that file from your ROM. The steps are in [android/README.md](https://github.com/AriaMoKr/Starship/blob/main/android/README.md#installing).

**Live view on a tablet (optional):** Open `Starship-Live-View-v1.5-Android.apk` on it and allow the installation. It needs Android 10 or newer, the same Wi-Fi as the headset (5 GHz is best), and the four printed markers on your table. In the headset's menu, under AR, switch on "Live view on a tablet". The rest is in [android/README.md](https://github.com/AriaMoKr/Starship/blob/main/android/README.md#a-live-view-on-a-tablet).

**Updating later:** unpack the new version over the old one, or install the new app over the old one. Settings, saves and game data stay.

## Good to know

- Tested on Windows 11, on a Quest 3, and on a Galaxy Tab S7. The app for phones and tablets has only had a short try on that tablet, by touch; everything else about it was tested on an emulator. No phone has tried it yet, and other headsets haven't been tried either.
- Playing over the network has been tried between one Quest 3 and one PC. Everything else, such as three and four players, Windows with Linux, or a phone with a PC, has only been tried with several copies on one PC. Two headsets can't play together yet, and nobody has tried it over the internet.
- When you play together on the Quest 3 in your own room, everything is in the 3D window. The miniature on the table is only there when you play alone.
- Playing over the network isn't encrypted, and whoever is in your home network can join while you wait for friends.
- For the live view the headset asks whether the game may use its cameras. It only looks for the printed markers there, and only while the live view is on. None of the apps sends a picture of your room anywhere.
- The Linux version has only run on a test system without a real graphics card so far, so please say how it goes on yours.
- The game writes a log into its `logs` folder. It helps to find out what went wrong.
