# The game as an app for the Quest

The same game as on the PC, running on the headset itself, without a PC. For the Quest 3; the Quest 2, Pro and 3S are
allowed in the app but untested.

One player: the headset draws only the pilot who wears it, so split screen and its menu are left out. So are the ROM
picker, the choice of renderer, save states and the update check.

## Building

1. Get the repository with its submodules, as in the [main README](../README.md#building-from-source).
2. Make `starship.o2r`, the port's own files, with a PC build: `cmake --build <build folder> --target GeneratePortO2R`.
   It lands in the main folder and goes into the app. Make it again whenever something in `port/` changes.
3. Install JDK 17 and, from the Android SDK, the platform 35, the build tools 34.0.0, the NDK 27.3.13750724 and the CMake
   3.31.6. `ANDROID_HOME` has to name the SDK's folder.
4. Build:

   ```sh
   cd android
   ./gradlew assembleRelease
   ```

   The app is then `app/build/outputs/apk/release/app-release.apk`. CMake applies the patches to libultraship as on the PC,
   and downloads the libraries that a PC takes from its system or from vcpkg.

The app is signed with the debug key of the computer that builds it (`~/.android/debug.keystore`). Keep that file: the
headset accepts an update only from the same key, and removing the app first deletes its saves.

## Installing

Take the app from the [releases page](https://github.com/AriaMoKr/Starship/releases/latest) (`Starship-Co-op-…-Quest3.apk`),
or the one you've built. The headset needs developer mode. Connect it with a USB cable and allow the connection in the
headset. `adb` is in the Android SDK's `platform-tools`:

```sh
adb install -r Starship-Co-op-v1.1-Quest3.apk
```

The headset refuses an app from the releases page over one that you've built yourself, and the other way round: they have
different keys. Copy your saves first (see below), then remove the old one.

The app appears in the headset's Library, under Unknown Sources. The game data isn't in it. If it's missing, the app says
so in the headset, with these steps:

1. Make `sf64.o2r` from your own ROM: start the PC version once and choose the ROM. The file is then next to the game.
2. Start the app once, so that it makes its folder.
3. Copy the file there:

   ```sh
   adb push sf64.o2r /sdcard/Android/data/io.github.ariamokr.starship/files/
   ```

Saves (`default.sav`), settings (`starship.cfg.json`), logs and mods are in the same folder. Never share an app or a folder
that holds `sf64.o2r`: it's made from the ROM. That's why the app takes no part in the headset's cloud backup. To keep your
saves elsewhere too, copy them:

```sh
adb pull /sdcard/Android/data/io.github.ariamokr.starship/files/default.sav
```

## Controls

As in the PC version's VR, see the [main README](../README.md#controls). Hold the left stick down for half a second to
open the menu, and click it to close it again; the game pauses meanwhile. It also pauses when you open the headset's own
menu or take the headset off; then the menu button on the left controller goes on.

How many pictures a second the headset shows is set in the menu, under VR, "Refresh rate". It starts with 72. A Quest 3
on its charging cable kept 90 as well in the eight heaviest levels; how that is on battery, or at 120, hasn't been
measured. With the lights on, the headset reports more screen tears at 90 than at 72.

## In your own room (AR)

In the menu, under AR, "Play in my room (AR)" shows your own room with the game in it, instead of the game all around you:

- The flight through Corneria is a miniature, a strip 1 m wide and 2 m long at the height of a table, with an Arwing about
  6 cm wide.
- When its boss Granga comes, the miniature gets 1.6 m wide and shows more of the land, so an Arwing is about 4 cm wide
  there. The land turns under your ship, which always flies away from you.
- Everything else is behind a window in the room, in 3D: the menus, the map, the other levels, cutscenes, and the view from
  the cockpit. A click on the right stick changes between miniature and window, in the fight with Granga too.

To move the miniature or the window, pause the game or open the menu, then hold a grip and move your hand. With both grips
you change its size. "Put both back" puts them in front of you again: ahead is where you looked when you last held the Meta
button.

The headset itself puts its cameras' pictures behind the game. The app never gets them, so it doesn't need a permission for
that. The miniature always covers your hands and the furniture: it doesn't know where they are.

This needs a headset that shows the room to apps: with `XR_FB_passthrough` like the Quest 3, or with OpenXR's blend mode
`ALPHA_BLEND` like the Steam Frame. On others the switch in the menu can't be used and says so. The second way has only
been tried with a simulated headset. In flights through Corneria on a Quest 3 the game kept 90 pictures a second, in the
fight with Granga too, apart from some late ones in the miniature's first seconds.

## How it's built

- `src/port/vr/VRManager.cpp` is the VR for PC and headset. What differs is in `VRGraphicsD3D11.h` (PC) and
  `VRGraphicsGLES.h` (headset). `VR_STANDALONE` in `VRManager.h` marks what applies only when the game runs on the headset
  itself.
- AR is in `src/port/vr/VRRoom.h` (the window and the miniature: where they are and how the eyes see them) and
  `VRPassthrough.h` (asks the headset to show the room). `patches/libultraship-ar.patch` draws for them: the picture behind
  a window, or a scene seen from outside, with soft edges and nothing around it. `VR_ARMode` in `src/engine/fox_vrstate.c`
  decides what is shown as a miniature, and `VR_MiniaturePlace` where in the level it stands.
- `patches/libultraship-quest.patch` brings the library to Android, gives OpenGL ES the lights and the fade that Direct3D
  has, and makes the drawing code quicker, on the PC too.
- The headset's way of drawing can be tested on a Windows PC with an OpenXR runtime that takes OpenGL: configure a separate
  build folder with `-DUSE_OPENGLES=ON -DVR_OPENGL=ON`.
- `TestFlight.java` lets a PC start test flights over the cable: it takes the switches of `src/port/CoopTest.c` from a file
  in the app's folder, for one start only. `tests/quest_level_test.py` flies all levels that way and shows how smoothly
  each one runs ([tests/](../tests/README.md)).
- `make_icon.py` made the app's icon from the project's `logo.png`.
- `app/src/main/java/org/libsdl/app` is SDL 2.32.8's own, unchanged.

After RionRage's edition of Starship-VR, which goes back to
[SgtBilko76's](https://github.com/SgtBilko76/Starship-VR).
