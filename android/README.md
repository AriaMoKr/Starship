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

The headset needs developer mode. Connect it with a USB cable and allow the connection in the headset. `adb` is in the
Android SDK's `platform-tools`. In this folder:

```sh
adb install -r app/build/outputs/apk/release/app-release.apk
```

It appears in the headset's Library, under Unknown Sources. The game data isn't in the app. If it's missing, the app says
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

As in the PC version's VR, see the [main README](../README.md#controls). A click on the left stick opens the menu. The game
pauses when you open the headset's own menu or take the headset off; the menu button on the left controller goes on.

How many pictures a second the headset shows is set in the menu, under VR, "Refresh rate". It starts with 72. A Quest 3
on its charging cable kept 90 as well in the eight heaviest levels; how that is on battery, or at 120, hasn't been
measured. With the lights on, the headset reports more screen tears at 90 than at 72.

## How it's built

- `src/port/vr/VRManager.cpp` is the VR for PC and headset. What differs is in `VRGraphicsD3D11.h` (PC) and
  `VRGraphicsGLES.h` (headset). `VR_STANDALONE` in `VRManager.h` marks what applies only when the game runs on the headset
  itself.
- `patches/libultraship-quest.patch` brings the library to Android, gives OpenGL ES the lights and the fade that Direct3D
  has, and makes the drawing code quicker, on the PC too.
- The headset's way of drawing can be tested on a Windows PC with an OpenXR runtime that takes OpenGL: configure a separate
  build folder with `-DUSE_OPENGLES=ON -DVR_OPENGL=ON`.
- `TestFlight.java` lets a PC start test flights over the cable: it takes the switches of `src/port/CoopTest.c` from a file
  in the app's folder, for one start only. `tests/quest_level_test.py` flies all levels that way and shows how smoothly
  each one runs ([tests/](../tests/README.md)).
- `make_icon.py` made the app's icon from the project's `logo.png`.
- `app/src/main/java/org/libsdl/app` is SDL 2.32.8's own, unchanged.

After RionRage's edition of [Starship-VR](https://github.com/RionRage/Starship-VR-RionRage), which goes back to
[SgtBilko76's](https://github.com/SgtBilko76/Starship-VR).
