**SF64 co-op for PC and Android: VR, split screen and 3D at the same time, up to 4 players, on one PC or each at a device of their own. There's also an app for the Quest 3 itself. On the headset, on phones and on tablets the game can stand on your own table (AR), and several players can share one table.**

This is RionRage's Co-op Unleashed v1.0 with many fixes and some new things. It isn't a release of RionRage or HarbourMasters.

> **You need your own SF64 ROM** (US 1.0 or 1.1, `.z64`). No game files are included.

## Which download?

| For | File | What you get |
|---|---|---|
| Windows 10/11 | `Starship-Co-op-…-Windows.zip` | 1 to 4 players, on one PC or over the home network, one of them in VR if you like |
| Linux | `Starship-Co-op-…-Linux.tar.gz` | 1 to 4 players, on one PC or over the home network, without VR |
| An Android phone or tablet | `Starship-Co-op-…-Android.apk` | 1 player, with a gamepad or by touch, on the screen or on your own table, also together with friends in the home network |
| Quest 3, without a PC | `Starship-Co-op-…-Quest3.apk` | 1 player, in VR or in your own room, also together with friends in the home network |
| Optional, for AR: four markers to print | `Starship-Live-View-markers.pdf` | They keep the game in its place on the table, and several players can share it |
| Optional, beside a Quest 3: an Android tablet or phone | `Starship-Live-View-…-Android.apk`, with the markers | Not the game itself: it shows your table with the miniature live, and takes photos and videos |

## New in v1.6

**AR on phones and tablets:** the flights through Corneria and Meteo stand on your own table, as a miniature in the picture of the device's camera. Until now only the Quest 3 had that. Switch it on in the menu under "AR", point the camera at the table, and tap where the game should stand.

**One table for several players:** in a game together, a Quest 3, phones and tablets can show the same miniature at the same place on your table, with everybody's ships in it.

1. Print the four markers (`Starship-Live-View-markers.pdf`), lay them flat on the table around the place for the game, and switch on AR on every device.
2. Start a game together as described below, and sit side by side.
3. Look at the markers for a moment, each with their own device. Whoever moves the miniature, moves it for all.

- With the markers the miniature doesn't drift, also when you play alone on a phone or tablet, and the next time it's back in its place by itself.
- Together, Corneria's boss plays in the window or on the screen, not on the table.
- AR on phones and tablets runs on Google Play Services for AR (ARCore), which is provided by Google and governed by the [Google Privacy Policy](https://policies.google.com/privacy). The camera's picture stays on the device.

Whoever plays together needs v1.6 on all devices. [Some sketches](https://github.com/AriaMoKr/Starship#ways-to-play) show the many ways to play.

## New in v1.5

- **The game on Android phones and tablets,** without a PC and without a headset, with a gamepad or by touch. The app reads your ROM on the device itself. When a device is too slow, the resolution goes down by itself.
- **The first start is much shorter:** reading your ROM takes about a quarter of the time.
- **Co-op: Players 2 to 4 get what only Player 1 had:** the arrows that show where the boss is and where the way goes on, targets that dodge their lock-on, rocks and bubbles that come up around them, and much more.
- **Co-op: the heat on Solar wears down every ship,** each by how low it flies. The ships share it, because everybody needs silver rings now.
- **Post effects work without anti-aliasing, too,** and in versus mode for all players.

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

**Android phone or tablet:** It needs Android 10 or newer and a 64-bit ARM processor. Open `Starship-Co-op-v1.6-Android.apk` on the device and allow the installation. Copy your ROM to the device, start the app and press "Choose your ROM". More is in [android/README.md](https://github.com/AriaMoKr/Starship/blob/main/android/README.md#on-a-phone-or-tablet).

**Quest 3:** The headset needs developer mode. Install the app with `adb install -r Starship-Co-op-v1.6-Quest3.apk`, start it once, and copy `sf64.o2r` to it. The PC version makes that file from your ROM. The steps are in [android/README.md](https://github.com/AriaMoKr/Starship/blob/main/android/README.md#installing).

**Live view on a tablet (optional):** Open `Starship-Live-View-v1.6-Android.apk` on it and allow the installation. It needs Android 10 or newer, the same Wi-Fi as the headset (5 GHz is best), and the four printed markers on your table. In the headset's menu, under AR, switch on "Live view on a tablet". The rest is in [android/README.md](https://github.com/AriaMoKr/Starship/blob/main/android/README.md#a-live-view-on-a-tablet).

**Updating later:** unpack the new version over the old one, or install the new app over the old one. Settings, saves and game data stay.

## Good to know

- Tested on Windows 11, on a Quest 3, and on a Galaxy Tab S7. On that tablet the game ran with 58 to 60 pictures a second, by touch, with an Xbox controller, and on the table in AR; everything else about the app was tested on an emulator. No phone has tried it yet, and other headsets haven't been tried either.
- Playing over the network has been tried between a Quest 3 and a PC, and between a Quest 3 and the tablet, also around one table. Everything else, such as three and four players, Windows with Linux, or a phone with a PC, has only been tried with several copies on one PC. Two headsets can't play together yet, and nobody has tried it over the internet.
- Playing over the network isn't encrypted, and whoever is in your home network can join while you wait for friends.
- For the live view, and when several players have the miniature on one table, the headset asks whether the game may use its cameras. It only looks for the printed markers there, and only while that's needed. None of the apps sends a picture of your room anywhere.
- The Linux version has only run on a test system without a real graphics card so far, so please say how it goes on yours.
- The game writes a log into its `logs` folder. It helps to find out what went wrong.
