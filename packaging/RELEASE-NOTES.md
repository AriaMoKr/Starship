**Star Fox 64 co-op for PC: VR, split screen and 3D at the same time, up to 4 players, on one PC or each at a device of their own. There's also an app for the Quest 3 itself, which puts the game into your own room (AR), and a tablet can show that live.**

This is RionRage's Co-op Unleashed v1.0 with many fixes and some new things. It isn't a release of RionRage or HarbourMasters.

> **You need your own Star Fox 64 ROM** (US 1.0 or 1.1, `.z64`). No game files are included.

## Which download?

| For | File | What you get |
|---|---|---|
| Windows 10/11 | `…-Windows.zip` | 1 to 4 players, on one PC or over the home network, one of them in VR if you like |
| Linux | `…-Linux.tar.gz` | 1 to 4 players, on one PC or over the home network, without VR |
| Quest 3, without a PC | `…-Quest3.apk` | 1 player, in VR or in your own room, also together with friends at PCs |
| Optional: an Android tablet or phone | `Starship-Live-View-…-Android.apk`, and `Starship-Live-View-markers.pdf` to print | An extra for the Quest 3: shows your table with the miniature live, and takes photos and videos |

## New in v1.4

**Play together in the home network, everybody at a device of their own.** Up to four PCs, or a Quest 3 with up to three PCs. Each of you sees only your own view, on the whole screen, and hears the game from your own ship.

1. One player waits: F1 > Co-op > Play over the network > **Wait for friends**. Whoever wears a headset has to be this one; on the Quest 3, "Play over the network" is in the headset's menu.
2. The others choose **Look for a friend's game** in the same menu and join.
3. The first player presses **Start together**.

Versus matches work, too; there everybody sees all the views. Everybody needs v1.4 and game data from the same version of the ROM. Windows and Linux can be mixed. The first player's settings, cheats and save file count for everybody. In a normal home network the buttons answer as quickly as when you play alone. If nobody finds the game that waits, a firewall is the usual reason: [README.md](https://github.com/AriaMoKr/Starship/blob/main/README.md#playing-over-the-network) tells what to do, and all the rest.

Also new:

- **Windows: Xbox controllers that stayed silent on some PCs work now.**
- **Co-op: Players 2 to 4 now see their own surroundings**, in split screen, too. In the open levels the ground could go missing under them, and planets in their sky, when Player 1 was in another part of the level. Friends who fly in the cockpit view now show up as ships, and a hit flashes on the ship that was hit. A few small things still go by Player 1, such as the arrows that point to some bosses.
- **Macbeth:** the train no longer goes astray past the end of its track.
- **Linux:** the game now starts on a plain Ubuntu or Debian desktop, where a library was missing before. It starts again by itself when the number of players changes, and save states (F5 and F7) work there, too.

## New in v1.3

This is for the Quest 3 with a tablet beside it.

- **Hold an Arwing between your fingers:** a hand in front of the miniature now stays in front of it in the tablet's picture.
- **Videos have the game's sound.**
- **Smoother, and freer:** the tablet's picture has more pictures a second, and it may stand in the middle of the level's way. Rocks and buildings no longer block its lens.
- **Photos and videos are upright** when you hold the tablet upright.

The two apps belong together: update the one on the Quest and the one on the tablet.

## New in v1.2

- **Starship Live View, an optional app for a tablet:** while you play in your own room, others see your table through the tablet, with the miniature on it, and can carry it around. It takes photos and videos of you, your room and the game in one picture.
- **Meteo as a miniature:** its asteroids float all around your table, and its boss flies in over your head.
- **Stopping for a picture:** on the Quest 3, Y stops the game exactly as it is, without a pause screen. X then hides the miniature from you, so that you can see the tablet.
- **Pictures from outside** also work without the app: a phone beside the table takes the photo, and a tool on a PC adds the miniature.
- **In VR the ground's pattern** no longer shakes or flickers at more than 60 pictures a second.

## New compared with RionRage's v1.0

- **An app for the Quest 3**, without a PC. In your own room, Corneria with its boss and Meteo are miniatures on your table; everything else plays in a 3D window.
- **Enemies and hazards hit every player**, not only Player 1, and every player's final hits and extra lives count.
- **Two crashes are fixed:** at Macbeth's boss, and a rare one in split screen.
- **VR starts without SteamVR too**, for example with a Quest over Link, and the menus in the headset work. Hold the left stick down for half a second to open the menu.
- **Your settings are safe**, even if the PC goes off while they're being saved.
- **Folder names with letters like ü or Ł** no longer keep the game from starting or from finding your ROM.

[CHANGELOG.md](https://github.com/AriaMoKr/Starship/blob/main/CHANGELOG.md) has the whole list.

## Installing

**Windows:** Unpack the zip into a folder of its own and start `Starship.exe`. Windows may warn that it doesn't know the program, because it isn't signed: click "More info", then "Run anyway". The game then asks for your ROM and sets itself up, which takes about a minute.

**Linux:** Unpack the archive, start `start.sh` and choose your ROM. It needs a system with glibc 2.39 or newer, such as Ubuntu 24.04, Debian 13 or later ones.

**Quest 3:** The headset needs developer mode. Install the app with `adb install -r Starship-Co-op-v1.4-Quest3.apk`, start it once, and copy `sf64.o2r` to it. The PC version makes that file from your ROM. The steps are in [android/README.md](https://github.com/AriaMoKr/Starship/blob/main/android/README.md#installing).

**Tablet (optional):** Open `Starship-Live-View-v1.4-Android.apk` on it and allow the installation. It needs Android 10 or newer, the same Wi-Fi as the headset (5 GHz is best), and the four printed markers on your table. In the headset's menu, under AR, switch on "Live view on a tablet". The rest is in [android/README.md](https://github.com/AriaMoKr/Starship/blob/main/android/README.md#a-live-view-on-a-tablet).

**Updating later:** unpack the new version over the old one. Settings, saves and game data stay.

## Good to know

- Tested on Windows 11 and on a Quest 3, there also with the PC version over Link, and the tablet's app on a Galaxy Tab S7. Other headsets and tablets haven't been tried.
- Playing over the network is new. It has been played between one Quest 3 and one PC. Three and four players, and Windows with Linux, have only been tried with several copies on one PC. Two headsets can't play together yet, and nobody has tried it over the internet.
- When you play together on the Quest 3 in your own room, everything is in the 3D window. The miniature on the table is only there when you play alone.
- Playing over the network isn't encrypted, and whoever is in your home network can join while you wait for friends.
- The tablet finds bare hands by itself, with a model from Google that's part of the app. That's why it has 22 MB now. Sleeves and most other things are still covered by the miniature. The button "Hands" switches it off.
- If the tablet has Google Play Services for AR, the app uses that to follow its movement. On a weak 2.4 GHz Wi-Fi the miniature can stand still or vanish for a moment.
- While the game is paused, it's silent, and so is a video that you record then.
- For the live view the headset asks whether the game may use its cameras. It only looks for the printed markers there, and only while the live view is on. Neither app sends a picture of your room anywhere.
- The Linux version is new. So far it has only run on a test system without a real graphics card, so please say how it goes on yours.
- The game writes a log into the `logs` folder beside it. It helps to find out what went wrong.
