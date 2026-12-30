# The game as an app for the Quest, and for phones and tablets

Three apps are made from this folder:

- **For the Quest 3:** the same game as on the PC, running on the headset itself, without a PC. Most of this page is about it. The
  Quest 2, Pro and 3S are allowed in the app but untested. One player: the headset draws only the pilot who wears it, so split
  screen and its menu are left out. So are the ROM picker, the choice of renderer, save states and the update check.
- **For phones and tablets:** the same game without a headset, with a gamepad or by touch. See
  [On a phone or tablet](#on-a-phone-or-tablet).
- **The live view:** an extra for the Quest 3. See [A live view on a tablet](#a-live-view-on-a-tablet).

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

   The apps are then `app/build/outputs/apk/release/app-release.apk` for the Quest, `mobile/build/outputs/apk/release/mobile-release.apk`
   for phones and tablets, and `view/build/outputs/apk/release/view-release.apk`, the live view. `:app:assembleRelease` builds only the
   first one, and so on. CMake applies the patches to libultraship as on the PC, and downloads the libraries that a PC takes from its
   system or from vcpkg.

The apps are signed with the debug key of the computer that builds them (`~/.android/debug.keystore`). Keep that file, and keep it
to yourself: a device accepts an update only from the same key, and removing an app first deletes its saves.

GitHub builds the apps, too, with `.github/workflows/main.yml` and without a cable or an SDK of your own. For apps that can
update yours it needs the same key: `base64 -w0 ~/.android/debug.keystore` turns the file into text, which becomes the
repository's secret `ANDROID_KEYSTORE` (Settings, Secrets and variables, Actions). A machine that does nothing else signs the
apps with it, so the build itself never sees the key. Without that secret, the apps have a key that was made for that run only,
and a release goes without them. A fork of this repository also needs IDs of its own, and names them and its key's certificate
in `packaging/make_downloads.py`.

## Installing

Take the app from the [releases page](https://github.com/AriaMoKr/Starship/releases/latest) (`Starship-Co-op-…-Quest3.apk`),
or the one you've built. The headset needs developer mode. Connect it with a USB cable and allow the connection in the
headset. `adb` is in the Android SDK's `platform-tools`:

```sh
adb install -r Starship-Co-op-v1.6-Quest3.apk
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

As in the PC version's VR, see the [main README](../README.md#controls), with one difference: X alone answers ROB and radio
calls. Y stops the game exactly as it is, with nothing in front of it, so that you can look around or take a picture, and
lets it go on. Hold the left stick down for half a second to
open the menu, and click it to close it again; the game pauses meanwhile. It also pauses when you open the headset's own
menu or take the headset off; then the menu button on the left controller goes on.

How many pictures a second the headset shows is set in the menu, under VR, "Refresh rate". It starts with 72. A Quest 3
on its charging cable kept 90 as well in the eight heaviest levels; how that is on battery, or at 120, hasn't been
measured. With the lights on, the headset reports more screen tears at 90 than at 72.

## Playing together with friends at PCs

You in the headset, up to three friends at PCs, and each of you sees only your own view. The [main
README](../README.md#playing-over-the-network) tells how it works and what everybody needs. This is new. So far it has been
played with one Quest 3 and one PC: the headset kept 90 pictures a second.

1. In the headset, open the menu: **Play over the network** > **Wait for friends**.
2. On the PC: F1 > Co-op > Play over the network > **Look for a friend's game**, and join when "Quest 3" shows up.
3. In the headset, press **Start together** in the same menu.

- In the headset you're always Player 1. Two headsets can't play together yet.
- In AR the miniature is there, too, with everybody's ships in it. Friends at PCs see their own view as always. And who sits at your table
  with a phone or tablet can have [the same miniature at the same place](#one-table-several-players). Only Corneria's boss Granga stays
  behind the window: the miniature follows one ship there, and turns with it.
- Only you can pause, with the menu button on the left controller, and it stops for everybody. Opening the menu or pressing Y
  doesn't stop a game together.
- When you take the headset off for a moment, the others wait for you, and your game waits for them, too.
- The buttons answer best when the headset is in the router's 5 GHz network and the PC on a cable.

### One table, several players

The miniature can stand on one table for several players, at the same place for all of them: for one in a Quest 3, and for others with
phones or tablets that can do AR. Everybody flies their own ship. This is new. So far it has been played with one Quest 3 and one Galaxy Tab
S7: the headset kept 90 pictures a second, and the tablet 58 to 60.

1. Print the four markers at their real size (`Starship-Live-View-markers.pdf` from the
   [releases page](https://github.com/AriaMoKr/Starship/releases/latest), or `python android/make_markers.py`) and lay them flat on the
   table, around the place where the miniature will be and about 70 x 50 cm apart. They may lie under it.
2. Everybody switches AR on in the menu, and you start a game together as described above.
3. Look at the markers for a moment, each with their own device. From then on the miniature stands at the same place for everybody. The headset
   asks whether the game may use its cameras: they only look for the markers, and go off again when nobody else has the miniature.

- Whoever puts the miniature somewhere else or changes its size does it for all: in the headset with the grips while the menu is open, on a
  phone or tablet with "Choose its place" in the menu. If you let go of it less than 3 cm above or below the table, it settles on the table
  by itself.
- Sit side by side: the ships fly in the same direction for everybody. Yours is the one with the aiming frames in front of it, and
  everybody's lasers and engines have a colour of their own.
- The menu says under AR whether the markers are found.
- The next time you play together at this table, the miniature goes back to its place by itself, as long as the markers still lie as they did.
- A phone or tablet should see at least one marker now and then, better two: on a stand, turn it so that they stay in its picture. After two or
  three minutes without any, its miniature can be a few centimeters off, until it sees one again.
- If a marker gets moved, the others say so, and it counts from its new place after a few seconds. Don't move all of them at once: the
  miniature would go along.

## In your own room (AR)

In the menu, under AR, "Play in my room (AR)" shows your own room with the game in it, instead of the game all around you:

- The flight through Corneria is a miniature, a strip 1 m wide and 2 m long at the height of a table, with an Arwing about
  6 cm wide.
- When its boss Granga comes, the miniature gets 1.6 m wide and shows more of the land, so an Arwing is about 4 cm wide
  there. The land turns under your ship, which always flies away from you.
- Meteo is as large as that fight. It has no ground: asteroids float above the table, below it and to both sides, and its
  boss flies in over your head. What would come closer to your eyes than 15 cm fades away before.
- Everything else is behind a window in the room, in 3D: the menus, the map, the other levels, Meteo's warp zone, cutscenes,
  and the view from the cockpit. A click on the right stick changes between miniature and window, in the fight with Granga
  too.

To move the miniature or the window, pause the game or open the menu, then hold a grip and move your hand. With both grips
you change its size. "Put both back" puts them in front of you again: ahead is where you looked when you last held the Meta
button.

The headset itself puts its cameras' pictures behind the game. The app doesn't get them for that, so it needs no permission.
(It only asks for one for the live view on a tablet, see below.) The miniature always covers your hands and the furniture: it
doesn't know where they are.

This needs a headset that shows the room to apps: with `XR_FB_passthrough` like the Quest 3, or with OpenXR's blend mode
`ALPHA_BLEND` like the Steam Frame. On others the switch in the menu can't be used and says so. The second way has only
been tried with a simulated headset. In flights through Corneria on a Quest 3 the game kept 90 pictures a second, in the
fight with Granga and in Meteo too, apart from some late ones in the miniature's first seconds.

## Pictures from outside

The headset's own pictures show what the player sees. For one with the player and their room in it, a phone or tablet
beside the table takes the photo, and at the same moment the game draws the miniature as seen from there. A tool on a PC
puts both together:

1. Put the phone or tablet beside the table, so that its camera sees you and all four corners of the table. It has to
   stand still. In its camera app, switch the self-timer off. Connect it and the headset to the PC by USB, with USB
   debugging allowed on both. Without cables: while a device is plugged in, `adb -s <its serial number> tcpip 5555`,
   then `adb connect <its Wi-Fi address>:5555`, and unplug it. That lasts until the device is started anew.
2. On the PC, start `python android/outside_pictures.py`. It needs Python with numpy and Pillow, and Android's
   platform-tools. With `--show` the finished pictures also appear on the phone's screen; with its front camera, that
   faces you.
3. In the headset's menu, under AR, press "Pictures from outside: set up". Then touch the camera with the front of the
   right controller and pull the trigger, and do the same at the table's four corners, one after the other. Each time a
   short buzz tells you that it has been noted. Close the menu. (The button isn't there while the live view, see below, finds
   everything by itself.)
4. While the miniature is there, click the left stick shortly. The controllers buzz three times, and at the long buzz
   the picture is taken, so hold still for a moment. To choose the scene, stop the game with Y before.
5. At the first picture a window with the photo opens on the PC: click the table's corners there, best in the same
   order. (The headset may fall asleep meanwhile. The pictures are on the PC by then.)

The finished picture is in the folder `outside`, beside the photo and the game's picture. The latter is a PNG file with
a transparent background, for whoever wants to put them together in another program, or with another room. The miniature
always covers the photo, even where your hand is nearer to the camera. Setting up again is only needed after the game or
the phone has been moved or started anew.

## A live view on a tablet

While you play, somebody else can look at your table through a tablet or phone, and sees you, your room and the miniature in
one picture. They can carry it around, take photos and record videos. It has its own small app, "Starship Live View", and
needs neither a PC nor the tool above. This is new, and has only been tried with a Quest 3 and a Galaxy Tab S7 yet.

1. The tablet needs Android 10 or newer. Take the app from the
   [releases page](https://github.com/AriaMoKr/Starship/releases/latest) (`Starship-Live-View-…-Android.apk`), of the same
   version as the one on the headset. Open it on the tablet and allow the installation, or connect the tablet by USB and use
   `adb install -r`. `gradlew :view:assembleRelease` makes it from the source (what that needs is said under
   [Building](#building)).
2. Print the four markers at their real size: `Starship-Live-View-markers.pdf` from the same page, or
   `python android/make_markers.py`. Put them on the table where the miniature is going to be, about 70 x 50 cm apart: they
   may lie under it. Then the tablet nearly always sees some of them. They may be cut out along the black square, or stand
   (each sheet can be folded to a stand).
3. In the headset's menu, under AR, switch on "Live view on a tablet", and start the app on the tablet. Both have to be in
   the same Wi-Fi. They find each other.
4. The first time, the headset asks whether the game may use its cameras (perhaps in two questions). It needs them to find
   the markers. After a "no" by mistake, switch the live view off and on: then it asks again.
5. Look at the markers with the headset, from close by, and point the tablet at the table. The tablet says what's still
   missing. It needs two of the markers in its picture, or one from close by.

After that the miniature is in the tablet's picture whenever it's on your table. The markers aren't: the app paints them over
with the colors around them. The headset has to be worn: it doesn't draw anything while it lies on the table. The tablet may
even stand in the middle of the level's way: cliffs and buildings that come between it and the ship are lowered there.

A hand in front of the miniature stays in front of it there, so somebody can touch a ship for a photo. The tablet looks for
bare hands in its camera's pictures, and the game tells it where the ship and the player's controllers are: a hand behind the
ship is covered. Controllers that lie on the table don't count. Sleeves, controllers and other things aren't recognized, so
the miniature still covers those. On the screen a fast hand may lose a bit of its edge; photos and videos wait until the
tablet has found it. That takes some of the tablet's power: "Hands" switches it off and on.

If the tablet has "Google Play Services for AR" (ARCore; most newer ones do, or get it from the Play Store), that also follows
how the tablet moves through the room, with its main camera. Then the miniature stays where it is while no marker is in the
picture, and the markers only have to be seen at first and now and then. Its pictures are 16:9 then: with taller ones the camera
can't keep up beside the service. "Other camera" goes on to the same camera without that, and to the others, which only have the
markers. Those pictures are 4:3, and show a bit more above and below. Should Google's service bring the app down twice in a row, the app
leaves it out until you choose it again there.

The miniature comes over the Wi-Fi as a video. That takes as much as the network has room for, up to 14 million bits a second.
When nothing gets through for a moment, the miniature stands still where it is, and the tablet says why. The 2.4 GHz band is
often crowded: if your router has a 5 GHz one, connect both to that.

"Photo" and "Video" save what the tablet shows in its gallery. A video has the game's sound, which the headset sends
meanwhile; nothing is recorded with the tablet's microphone. Held upright, the tablet still makes upright photos and videos,
although its buttons stay across. The volume keys take a photo, too, and so do small remote controls for cameras, which press
one of these. "Timer" makes both wait for 3 or 10 seconds: the tablet counts and beeps, and the controllers buzz in the last
three. A short click on the left stick takes a photo as well, three seconds later. The miniature needs a fraction of a second
to arrive. Photos and videos wait for it, so that both belong to the same moment. The screen doesn't: it always shows the
camera's newest picture, with the last miniature moved to its place there.

For pictures, stop the game with Y. While it stands still, the grips move the miniature as in a pause, and X hides it in the
headset, so that you see the tablet in your hands. The tablet goes on showing it. It stays hidden when the game goes on with
Y, for videos. X brings it back at any time. It also comes back when the level is over, or when no tablet has been connected
for ten seconds.

Headsets that don't let apps use their cameras need more help, and so does the Quest 3 if you say no in step 4: press
"Pictures from outside: set up" in the same menu. Then touch the lens of the tablet's camera with the front of the right
controller and pull the trigger, and do the same at the point in the middle of each marker, while the tablet stands still and
sees all four. That also works without markers: touch any four points of the table, and tap them in the app ("Set by hand").
Then the tablet has to stand still all the time.

Neither the app nor the game sends the pictures of your room anywhere. The game only looks for the markers in the headset's
pictures, and only while the live view is on and a tablet is connected; it keeps and sends none of them. The tablet finds hands
by itself, too. What goes through your home network, not encrypted, is where the markers, the tablet, the ship, the player's head
and the controllers are, the miniature, and the game's sound while a video is recorded, to the first tablet that asks for it.
Google Play Services for AR runs on the tablet itself and is Google's (the app says so at the start, and names Google's privacy
policy). The app keeps notes of its last starts in `Android/data/io.github.ariamokr.starship.view/files/logs`: how well it knew
its place, how late the miniature was. No pictures.

## On a phone or tablet

The same game for Android phones and tablets, for one player. It runs on Android 10 or newer with a 64-bit ARM processor. This is new:
how well it runs depends on the device. When it's too slow, the resolution goes down by itself.

1. Install `Starship-Co-op-…-Android.apk` from the [releases page](https://github.com/AriaMoKr/Starship/releases/latest). When you open
   the file on the device, Android asks whether that app may install others. Or use a PC: `adb install -r <the file>`.
2. Copy your ROM to the device: the US version, 1.0 or 1.1, as `.z64`, `.n64` or `.v64`, also in a `.zip`.
3. Start the app and press **Choose your ROM**. It reads the ROM there and then, which can take a minute, but only once. Nothing is
   sent anywhere. (It also takes an `sf64.o2r` that the PC version has made.)

**With a gamepad,** by Bluetooth or on a cable: A is the laser (hold it to charge), X a bomb, the right trigger boosts, the left one
brakes, the shoulder buttons tilt (twice: a barrel roll). The right stick answers the radio (to the right) and changes to the cockpit
(up). Under Settings > Controller you can change that.

**By touch:** the left thumb steers, from wherever it comes down. The right one has the laser, with bomb, brake and boost around it.
"Roll" above the thumbs tilts the ship while you hold it, and a short tap does a barrel roll. At the top are the radio, the pause and
the cockpit. Outside of the flight there are only buttons that do something then, and they say what: "Skip" in the intro, "OK" and "Back"
in the menus. (As in the original, a planet's briefing can only be skipped once you've played there.) When you use a gamepad, the
buttons go. Under Settings > Buttons on the screen you can change their size, their height and how well they can be seen.

- **The menu** opens with the button at the top of the screen (it fades, a touch brings it back), with the system's "back", or with
  "back" on the gamepad. Use a finger, or move the pointer with the left stick: A picks, the right stick scrolls, B closes the menu. The
  game waits meanwhile, and also when you go to another app: START goes on then.
- **Keep this moment** in the first menu remembers where you are, and **Go back to that moment** takes you there again, until you quit.
- **Playing together** with friends in the home network works as on a PC, see the [main README](../README.md#playing-over-the-network):
  "Play over the network" is in the menu's top row. You can wait for the others, or join them. Whoever wears a headset has to be the one
  who waits.
- **Saves** (`default.sav`), settings (`starship.cfg.json`), logs and mods are in
  `Android/data/io.github.ariamokr.starship.mobile/files`, where a PC reaches them over USB. Never share an app or a folder that holds
  `sf64.o2r`: it's made from the ROM.

### On your own table (AR)

The flights through Corneria and Meteo can stand on your table, as a miniature in the picture of the device's camera: the same one that a
Quest 3 shows in your room. Everything else fills the screen as always. The device needs Google Play Services for AR (ARCore):
[Google's list](https://developers.google.com/ar/devices) names the ones that can have it.

1. In the menu, under **AR**, switch on **Play on my table (AR)**. The first time, Android asks whether the app may use the camera, and if
   Google Play Services for AR isn't there yet, Google Play opens.
2. Point the camera at your table and move it slowly from side to side. After a moment a ground plan lies on it, and a tap puts the game
   there. Before that, two fingers turn it and make it larger or smaller, and one finger pushes it up or down. With a gamepad: A, the right
   stick, and the left one. As long as the plan is yellow, how high the table is is only a guess. You can tap all the same: when the table
   itself is found, the game moves onto it. If the plan slides over the table while you move, it isn't at the right height yet: push it
   there. Push it far down to play on the floor.
3. Fly to Corneria. When the flight begins, the miniature is on the table. Walk around it, or put the device on a stand and use a gamepad.

- **Choose its place** in the menu puts it somewhere else, and **Size** is there, too. At 1.0 it's 1 m wide and 2 m long, as in the
  headset, and the Arwing is about 6 cm wide. The closer you hold the device, the more you see of it.
- The service needs light. A table on which it can see something is found within seconds, a plain dark one takes it much longer. A few things
  on it help, for example an open magazine.
- When the table is out of sight, or the device was moved too fast, the game waits until it knows its way again.
- On devices that can measure depth with their camera (Google's list calls that the Depth API), the game keeps measuring how high the table
  is, also during the flight, and stays on it.
- Best of all are the printed markers of the live view (`Starship-Live-View-markers.pdf` from the releases page). The device's sense of its own
  place drifts by some centimeters in a few minutes, above all on a plain table. With one or more of the markers flat on the table the
  miniature stays where it is, to a few millimeters. While you choose the place, those that are recognized have a green frame. The next
  time, the miniature is there again by itself as soon as the device sees them.
- In a game together with others the miniature is there, too, and with the markers [it's the same for everybody at the
  table](#one-table-several-players). The game doesn't wait then while you look for the table.
- The switch stays on, and the camera only starts when it's needed. When you start the app again, it asks for the place at the beginning
  of the next such flight.
- The camera's picture stays on the device. The app runs on Google Play Services for AR (ARCore), which is provided by Google and governed
  by the [Google Privacy Policy](https://policies.google.com/privacy).

## How it's built

- `src/port/vr/VRManager.cpp` is the VR for PC and headset. What differs is in `VRGraphicsD3D11.h` (PC) and
  `VRGraphicsGLES.h` (headset). `VR_STANDALONE` in `VRManager.h` marks what applies only when the game runs on the headset
  itself.
- AR is in `src/port/vr/VRRoom.h` (the window and the miniature: where they are and how the eyes see them) and
  `VRPassthrough.h` (asks the headset to show the room). `patches/libultraship-ar.patch` draws for them: the picture behind
  a window, or a scene seen from outside, with soft edges and nothing around it. `VR_ARMode` in `src/engine/fox_vrstate.c`
  decides what is shown as a miniature, and `VR_MiniaturePlace` where in the level it stands.
- `src/port/vr/VROutside.h` takes the pictures from outside, together with `outside_pictures.py` on the PC.
- The live view: `src/port/vr/VRLive.h` draws the miniature once more for each picture of the tablet's camera, `LiveVideo.h`
  makes a video of it with the headset's encoder, `LivePace.h` decides how much data that may be, `LiveSound.h` packs the
  game's sound, and `LiveLink.h` describes how both talk to each other. `src/port/interpolation/OtherCamera.cpp` turns what
  faces the player's eyes to the tablet's camera there. The tablet's app is in `view`: `CameraFeed.java` has the camera,
  `ArFeed.java` shares it with Google's AR service, `Whereabouts.java` knows where the tablet is, `Rims.java` how far the
  paper of a marker goes, and `Painter.java` puts both pictures together, with `Shift.java` for a miniature that was drawn
  for an earlier one. `Films.java` writes photos and videos, and `FilmSound.java` finds the sound that belongs to a video's
  pictures. `Hands.java` finds hands with a model for people from Google's MediaPipe ("selfie multiclass"), which Google's LiteRT
  runs on the tablet's graphics chip or processor, and `InFront.java` carries their outline over to the pictures in between. Both
  are under the [Apache License 2.0](view/src/main/assets/LICENSE-LiteRT.txt); a [list](view/src/main/assets/THIRD-PARTY-LICENSES.txt)
  in the app names them and Google's ARCore SDK. The model (16 MB) isn't in the repository: the first build gets it from Google and
  compares its checksum. The app's version for tests (`:view:assembleDebug`) can take files in place of the camera, and imitate the AR service
  (`TestFeed.java`).
- `src/port/vr/VREyes.h` and the game's `Eyes.java` find the markers with the headset's left camera: Java looks for them, and C++
  knows where the head was at that moment. On the PC, `TEST_EYES=<file>` names the markers' corners in the room instead.
- `markers` is for all three apps: `Markers.java` finds the markers in a picture, `Table.java` works out where they are in the room
  from the headset's and the tablet's views together, and `Tracker.java` follows the tablet's movement, with the AR service as
  its guide if there is one.
- One table for several players: each device finds the markers by itself. `src/port/vr/VRMarkers.h` puts the miniature where it belongs by
  them. Whoever has put it down last tells the others how the markers lie around it (`src/port/net/CoopNetTable.h`), and nothing more is
  needed. In the headset `src/port/vr/VRTable.h` does that, on phones and tablets `ArTable.cpp`. Both write into their logs, every 10 seconds,
  how the markers lie around the miniature that they show (`[table]`): that has to be the same.
- `patches/libultraship-quest.patch` brings the library to Android, gives OpenGL ES the lights and the fade that Direct3D
  has, and makes the drawing code quicker, on the PC too.
- The headset's way of drawing can be tested on a Windows PC with an OpenXR runtime that takes OpenGL: configure a separate
  build folder with `-DUSE_OPENGLES=ON -DVR_OPENGL=ON`.
- `TestFlight.java` lets a PC start test flights over the cable: it takes the switches of `src/port/CoopTest.c` from a file
  in the app's folder, for one start only. `tests/quest_level_test.py` flies all levels that way and shows how smoothly
  each one runs ([tests/](../tests/README.md)).
- The app for phones and tablets is in `mobile`; `HANDHELD` marks what is only for it in the game's code. `StartActivity.java` goes on to
  the game, or to `SetupActivity.java`, which makes the game data from the ROM with `src/port/handheld/Setup.cpp`. The menu for fingers
  and gamepads is in `Handheld.cpp` there, and the buttons on the screen in `TouchPad.cpp`. `patches/libultraship-mobile.patch` lets the
  library lay the menu over the picture, in the size that the screen needs.
- AR on a phone or tablet: `ArTable.cpp` there knows where the miniature stands, and draws it into the camera's picture. It's the headset's
  miniature: what both share is in `src/port/vr/VRMiniature.h`. `ArCamera.java` runs Google's AR service, and `ArCamera.cpp` is its other end
  in the game. `Heights.java` works out how high the table is from the depth picture: all the time, because the device's sense of its own
  height drifts. `Sheets.java` finds the printed markers beside the game, and tells where they are in the service's world just now.
  `STARSHIP_COOP_TEST_TABLE=hand`, `rough`, `drift`, `marks` or `fly` (see `src/port/CoopTest.c`) shows a made-up room instead of the camera's
  picture, for tests in an emulator.
- `game` is for both games: `GameActivity.java` is their start and end.
- `make_icon.py` made the app's icon from the project's `logo.png`, and `make_phone_icon.py` the one for phones from that.
- `game/java/org/libsdl/app` is SDL 2.32.8's own, unchanged.

After RionRage's edition of Starship-VR, which goes back to
[SgtBilko76's](https://github.com/SgtBilko76/Starship-VR).
