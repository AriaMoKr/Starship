<h1 align="center">Starship: Co-op Unleashed, AriaMoKr's fork</h1>
<p align="center"><b>SF64 co-op for PC: VR + split screen + 3D at the same time, up to 4 players on ONE PC</b></p>
<p align="center"><i>An unofficial fork of RionRage's Co-op Unleashed v1.0, with fixes of its own.</i></p>

<p align="center">
  <img alt="VR" src="https://img.shields.io/badge/VR-Windows%20%2B%20OpenXR-555">
  <img alt="Status" src="https://img.shields.io/badge/status-unofficial%2C%20work%20in%20progress-orange">
</p>

[**Starship: Co-op Unleashed**](#credits) by **RionRage** lets you play **SF64 co-op on PC**: local split
screen for two, three or four players through the whole campaign, and VR for one of them. Your friends fly the entire
game with you, alongside Falco, Slippy and Peppy: every planet, every boss and every branching route. It's built on
[Starship](https://github.com/HarbourMasters/Starship), the SF64 PC port by HarbourMasters.

This fork is Co-op Unleashed v1.0 with [changes of its own](#what-this-fork-changes).

> **Not a release of RionRage or HarbourMasters**, and not supported by them. Please report problems with this build here.

> **You need your own SF64 ROM** (US 1.0 or 1.1, `.z64`). No game files are included or downloaded.

## Ways to play

These are sketches, not pictures of the game.

![On your own: on the screen of a PC, tablet or phone; in VR, with the game all around you; AR with the headset, with two of the levels on your own table; AR with a tablet or phone, where the level appears in the camera's picture](docs/ways-to-play/1-on-your-own.jpg)

![Together: split screen for two to four at one PC; one in VR and up to three more on the PC's screen; up to four in the home network, everybody on their own device; headset and tablet at one table, with the same level at the same place](docs/ways-to-play/2-together.jpg)

![More ways, and ideas: somebody films it with a tablet; tablets and phones at one table; only ideas so far are two headsets at one table, and the same level on two tables in two homes](docs/ways-to-play/3-more-ways-and-ideas.jpg)

How to set them up: [split screen and VR on one PC](#vr-and-split-screen-at-the-same-time), [the home network](#playing-over-the-network), and
[the Quest 3, phones, tablets and AR](android/README.md).

## What this fork changes

**Co-op**

- **Everybody on a screen of their own.** Up to four PCs, phones or tablets in the same home network play one game together, each
  with its own player's view and sound. One of them can be a Quest 3. See [Playing over the network](#playing-over-the-network).
- **Every player is a target.** Enemy fire, and the hazards in Meteo, on Solar and in the fight with Andross, hit every
  player, not only Player 1. Shots and effects that only some of the players can see no longer vanish.
- **Every player counts.** On Sector Y's boss, any player's final hit counts, and the extra lives players earn are kept.
  Ships that wait to come back no longer stop shots.
- **Level intros can be skipped** with START, even on a fresh save. It can be switched off in Enhancements > Gameplay.
- **Fewer surprises.** A rare crash in split screen is gone, the co-op views look right in OpenGL and with anti-aliasing,
  and the same flight always plays out the same way. An [automatic test](tests/README.md) flies every level twice to
  check that.

**The game itself**

- **It also runs on Android phones and tablets,** for one player, with a gamepad or by touch, also together with friends in the
  home network. See [android/README.md](android/README.md#on-a-phone-or-tablet).
- **Macbeth no longer crashes.** The cable of its boss could get longer than the game has room for, mostly when it wasn't
  beaten by the end of the track, and sometimes in the fight before.
- **Mistakes of the original are corrected**, for example Peppy's place at the end of Katina, the light of the angler fish
  on Aquas, and "RANK IN!!" in the ending.

**VR**

- **It also starts by itself without SteamVR**, for example with a Quest over Link.
- **The headset has a menu of its own.** It always starts closed, picks what you point at, and doesn't show on the
  monitor, where the other players go on seeing their picture.
- **Reset and Quit ask first** in the headset, because they end the game for every player.
- **Quitting in the headset's own menu** (Meta's Quit, for example) closes the game.
- **Auto resolution** goes by the headset's own frames, so it no longer lowers a headset's resolution for nothing.
- **The menus don't get in anybody's way.** A gamepad's View button no longer opens the monitor's menu in VR, which
  stopped everybody's controls, and two quick trigger pulls beside the headset's menu no longer change the number of
  players.
- **It also runs on a Quest 3 itself**, without a PC: the same game as an app for the headset, for one player, in VR or in
  your own room (AR). See [android/README.md](android/README.md).
- **Others can watch on a tablet.** While you play in AR, a tablet or phone shows your table with the miniature, live, and
  takes photos and videos of you, your room and the game in one picture. See
  [A live view on a tablet](android/README.md#a-live-view-on-a-tablet).

## VR and split screen at the same time

**One pilot in a VR headset, up to three more on the monitor, all on one PC, all in the same mission.**

- **Real VR, not a flat screen in a headset.** The whole game is 3D with the headset's own field of view, hand-tuned
  depth for flying, the cockpit and cutscenes, the HUD on a virtual screen, and the stars and sun infinitely far away.
  Ported from the Starship-VR Frame edition by SgtBilko76 and RionRage.
- **The same gorgeous picture in both.** Lights, fog, clouds, ambient occlusion and every post effect are worked out for
  each eye, so the headset looks exactly like the monitor.
- **Everyone has their own controller.** The VR controllers are Player 1 (Steam Frame, Meta Touch or Pico: right grip
  boosts, left grip brakes); gamepads are Players 2 to 4 on the monitor, in any co-op layout.
- **It just works.** Get your headset ready (Meta Quest Link, Air Link, Virtual Desktop or SteamVR), then start the game:
  it goes into VR by itself. Without a headset it's plain co-op on the monitor, and it never starts SteamVR on its own.
  **Start in VR** in the **VR** menu (F1) can change that, and `--vr` or `--novr` choose for one start.
- **Stays smooth.** Auto resolution lowers the resolution a little at a time if the PC can't keep up, the monitor's first
  and the headset's last. Frame smoothing runs on the monitor too.
- **Every view 16:9** if you like: any layout, even three players in one window.
- **Stereo 3D for 3D TVs** is still in the 3D menu, for the monitor without a headset.

## Getting it

**[Download the latest release](https://github.com/AriaMoKr/Starship/releases/latest)**

| For | Download | What you get |
|---|---|---|
| **Windows 10/11** | `Starship-Co-op-…-Windows.zip` | 1 to 4 players, on one PC or over the home network, one of them in VR if you like |
| **Linux** | `Starship-Co-op-…-Linux.tar.gz` | 1 to 4 players, on one PC or over the home network, without VR. Hardly tried yet |
| **Quest 3**, without a PC | `Starship-Co-op-…-Quest3.apk` | 1 player, in VR or in your own room (AR), also together with friends at PCs. [How to install it](android/README.md#installing) |
| **Android phone or tablet** | `Starship-Co-op-…-Android.apk` | 1 player, with a gamepad or by touch, also together with friends in the home network. [How to install it](android/README.md#on-a-phone-or-tablet) |
| **Android tablet**, beside a Quest 3 | `Starship-Live-View-…-Android.apk` | An extra, not the game itself: your table with the miniature, live. [How it works](android/README.md#a-live-view-on-a-tablet) |

You can also [build it from source](#building-from-source).

1. **Unpack it** into a folder of its own and start `Starship.exe` (on Linux `start.sh`). Windows may warn that it doesn't
   know the program, because it isn't signed: click "More info", then "Run anyway".
2. **Point it at your ROM** when asked. The first launch sets the game up from it, which takes less than a minute.
3. **Plug in a controller for each player**, press **F1**, and in the **Co-op** menu pick the number of players (2, 3
   or 4). Controller 1 is Fox, controller 2 is Player 2, and so on. In VR, the headset's controllers are Player 1's and
   the first gamepad is Player 2's. Steam Input pads work automatically.

**Updates:** when the game starts on Windows, it asks GitHub whether this repository has a newer release, and offers to
open the download page. That can be switched off in the **Co-op** menu (F1). On Linux it doesn't ask: look at the
[releases](https://github.com/AriaMoKr/Starship/releases) now and then. Unpack the new version over the old one: settings,
saves and game data stay.

## What makes it co-op

- **The full campaign, together.** Two to four players fly every mission. Falco, Slippy and Peppy still fly with you,
  talk, need rescuing and open the alternate routes, so the original campaign is all there.
- **Every pilot is a real player.** Each player has their own laser upgrades, smart bombs, shields, lock-on reticle
  and HUD. Pick-ups go to whoever grabs them. Upgrades carry over from level to level and only reset when you die.
- **Shared pace, fair for everyone.** On-rails levels move at one speed, and any player's boost or brake sets it. A
  somersault moves only the player doing it: the others fly on, and the looper glides back into formation. Ships
  gently bump instead of hurting each other.
- **One team score.** Every player's hits count toward the score and the hit-bonus multiplier. The world map keeps
  your best score for each planet, even when you replay it.
- **All-range battles your way.** In all-range mode, players can shoot each other for half damage, but can't lock on
  to each other. Each player has their own radar: Player 2 is purple on it, Player 3 cyan and Player 4 orange.
- **Color-coded engines and shots.** Player 1's engine burns blue, Player 2's red, Player 3's green and Player 4's
  gold. Lasers and charge shots match, and so does the light they throw, so you can always tell who's who.
- **Retry the smart way.** Choosing **Retry** from the pause menu takes everyone back to the world map, without losing
  a life. On Venom, the level restarts on the spot instead.
- **Tougher enemies, if you want them.** The **Enemy health** option makes enemies and bosses take 2, 3 or 4 times as
  many hits, for bigger groups. Health bars look the same; they just go down more slowly. **Normal** is the original
  game.
- **Independent Flight Controls (experimental, off by default).** On rails in an Arwing, boosting moves only you ahead
  and braking lets only you drop back, within limits, and you glide back into formation afterwards. Enemies, radio and
  scripted events still follow the team. Everyone regroups for boss fights. It takes effect right away.

## Playing over the network

Everybody plays on a PC of their own, in the same home network, and sees only their own view on the whole screen. All of
them need the same version of the game, and game data from the same version of the ROM. Windows and Linux can be mixed. (Voice
packs have to be the same, too, and so do mods that change more than the looks and the sound.) A phone or tablet can take the place of
a PC (see [android/README.md](android/README.md#on-a-phone-or-tablet)). Somebody can also play in VR, or on a Quest 3 without a PC
(see [there](android/README.md#playing-together-with-friends-at-pcs)): then they have to be the one who waits.

1. **One player waits:** F1 > Co-op > Play over the network > **Wait for friends**. Windows may ask whether the game may be
   reached from your network: allow it for private networks.
2. **The others** open the same menu, choose **Look for a friend's game**, and join when it shows up. If it doesn't, they
   can type in the address that the first player's menu shows.
3. **The first player starts** with **Start together** in the same menu. Everybody goes to the title screen, and from there on
   you're in the same game: the first one is Player 1 and leads through the menus and the map. Versus matches work, too; there
   everybody sees all the views, as on one TV.

**Nobody shows up?** Then the firewall of the PC that waits keeps the others' calls away. (Or let somebody else wait.)

- Did you say no to Windows' question, or never see it? Windows Security > Firewall & network protection > Allow an app through
  firewall: tick `Starship.exe` for private networks.
- Windows may also treat your home network as a public one. Make it private: Settings > Network & internet, then the
  network's properties.
- Any other firewall has to let the game receive UDP on port 47300. On Linux with ufw: `sudo ufw allow 47300/udp`
- Does the PC that looks for the game run Linux with a firewall of its own? That one can keep the answers away. Then type in
  the address that the other PC shows, as in step 2.

The first player's settings, cheats and save file count for everybody, as they are at the start, and only their game writes its
save file. The others keep their own. Everybody keeps their own picture, sound volume and controls. Only how far one can see
the scenery goes by the first player, too.

Only the first player can pause, with START, and then it stops for everybody (the others' screens say so). Opening a menu
doesn't stop it. When somebody leaves, the game together ends, and all go back to their own title screen. Save states (F5)
aren't there meanwhile.

Every PC works out the whole game by itself, and only the button presses travel, so it needs hardly any data. In a normal
home network the buttons answer as quickly as when you play alone. If the connection is slow, the game sends them a step
earlier, which one feels a little; if it breaks off for a moment, everybody waits, up to three minutes. It's made for the home
network: over the internet nobody has tried it yet.

## Pick your screen

Press **F1** in the game and open the **Co-op** menu. Set **Players** to 2, 3 or 4; the game restarts by itself to apply
it.

**Two players**

| Layout | Best for |
|---|---|
| **Side by side (4:3)** | The classic look: two full 4:3 screens next to each other. |
| **Side by side (16:9 each)** | Two 16:9 pictures next to each other. |
| **Over and under (widescreen)** | Big TVs: Player 1 on top, Player 2 below, each as wide as the screen. |
| **Over and under (16:9 each)** | Two proper 16:9 pictures, one above the other. |
| **Separate window for Player 2** | Two monitors: drag Player 2's 16:9 window to the second screen. Double-click it, or press F11 in it, for full screen. |

**Three or four players**

| Layout | What you get |
|---|---|
| **One window** | Four players: a 2×2 grid of 16:9 views. Three players: Player 1 on top in 16:9, Players 2 and 3 below side by side in 4:3. |
| **Three / Four windows** (one per player) | Player 1 in the main window and every other player in a 16:9 window of their own, for several monitors or TVs. |
| **Two windows** | Players 1 and 2 side by side in the main window, Players 3 and 4 (or Player 3 alone, in 16:9) in a second window. |

## Looks: post effects, lights and stereo 3D

All optional, off by default, and for DirectX 11. Press **F1** to find them.

- **Post Effects menu.** Bloom, ambient occlusion, smoothing, sharpening, color grading and more. **Recommended look**
  turns on a tuned set in one click. None of it touches the HUD.
- **Dynamic lights.** Lasers, charge shots, bombs, explosions, engines and rings light up the ground, walls and ships
  around them.
- **Less pop-in.** In the Graphics menu, **Scenery draw distance** makes scenery appear further ahead, and **Fade in
  scenery** fades it in.
- **Stereo 3D for 3D TVs and projectors.** Side by side or top and bottom, for one to four players in one window, with
  separate depth settings for flying, the cockpit and cutscenes. It's in the **3D** menu. RionRage has only
  checked it on a normal screen so far, not on a real 3D TV.

Everything else from Starship is still here: high frame rates with smooth interpolation, widescreen, custom mods,
enhancements and cheats.

## Accessibility and comfort

- **No setup to learn:** pick your ROM on the first start, and play.
- **Controller-first:** every player uses a gamepad, including through Steam Input, and the F1 menu works with a
  controller or the Steam Deck touchscreen.
- **Play it your way:** Starship's options for frame rate, resolution, texture filtering, HUD and cheats (infinite
  lives, invincibility and more) all work in co-op, so newer players can keep up.
- **Readable at a glance:** separate HUDs, separate radars and color-coded engines for each pilot.
- Turn off split screen at any time in the Co-op menu to play the original one-player game.

## Controls

| | Default |
|---|---|
| Player 1 | Controller 1 (or keyboard: X fire, C bomb, Z bank, WASD steer, Space pause; it works while any of the game's windows has focus) |
| Players 2–4 | Controllers 2–4 |
| Menu | F1 |
| Full screen | F11 |

In VR, the headset's controllers are Player 1's:

| | |
|---|---|
| Fly | Left stick |
| Laser, hold to charge | A |
| Bomb | B |
| Roll left, roll right (twice: barrel roll) | Left trigger, right trigger |
| Boost | Right grip, or right stick forward |
| Brake | Left grip, or right stick back |
| Answer ROB and radio calls | X or Y |
| Cockpit view | Right stick click |
| Pause | Menu button |
| Menu | Hold the left stick down for half a second; a click closes it. Point with the right controller; its trigger or A picks |

## Changes

See [CHANGELOG.md](CHANGELOG.md).

## FAQ

**Does the original have co-op?**
No, only a versus mode. Co-op Unleashed adds one: up to three friends fly
the whole campaign with you on a split screen, as full members of the squadron.

**Does it need an emulator?**
No. It runs natively on Windows 10/11, with several screen layouts: side by side,
over and under, a 2x2 grid, or separate windows for more monitors.

**Does it work on Steam Deck?**
Co-op Unleashed did, with its Windows version running in Proton. This fork's Windows download should work the same way:
add `Starship.exe` to Steam as a non-Steam game and force a Proton version for it. Nobody has tried that yet, nor this
fork's Linux download on a Steam Deck. VR is for Windows and the Quest.

**Is it free? Do I need the game?**
It's free and open source. You need your own SF64 ROM (US version); none is included.

**Does it work with Steam Input and Xbox controllers?**
Yes. Controller N is Player N, including Steam Input pads.

**How is this different from Starship?**
[Starship](https://github.com/HarbourMasters/Starship) is HarbourMasters' native SF64 PC port for one player.
Co-op Unleashed is built on it and adds the co-op campaign, split screen, VR, and per-player HUDs, radars and upgrades.
This fork adds the changes listed [above](#what-this-fork-changes). Everything Starship offers (high frame rates,
widescreen, mods) still works.

## Building from source

Get this repository with its submodules:

```sh
git clone --recursive https://github.com/AriaMoKr/Starship.git
cd Starship
```

Then, in that folder, build it the same way as Starship: follow [docs/BUILDING.md](docs/BUILDING.md) from the step after
cloning. That guide is Starship's own, and the clone commands in it fetch HarbourMasters' Starship, which has neither
co-op nor VR.

The changes to libultraship are kept as patches in `patches/`, and CMake applies them to the `libultraship` submodule
when you configure. `CMakeLists.txt` says what each is for: the first two are Co-op Unleashed and its VR, the others this
fork's fixes and what the Android apps need. On Windows it also installs the OpenXR loader through vcpkg. The apps for the Quest
and for phones are built from the same sources: [android/README.md](android/README.md).

[tests/](tests/README.md) has an automatic test that flies every level twice, with another renderer, window and sound the
second time, and names the first difference. Co-op over the internet will depend on every PC playing the same game.

The version is in `include/coop_version.h`. The in-game update check reads this repository's releases
(`COOP_GITHUB_REPO` in that file) and offers only a release tagged newer than `v` + `COOP_VERSION`.

**Making a release:** raise `COOP_VERSION`, write [CHANGELOG.md](CHANGELOG.md) and `packaging/RELEASE-NOTES.md`, and push a
branch named `release/<version>`. GitHub then builds the downloads for Windows and Linux and the Android apps, and puts
them into a draft on the Releases page, which only the owner sees until they publish it. For the apps it needs their key,
as the repository's secret `ANDROID_KEYSTORE` (see [android/README.md](android/README.md#building)).
`packaging/make_downloads.py` packs the downloads; `packaging/make-release.ps1` and the installer in that folder are Co-op
Unleashed's and aren't used here.

## Credits

This fork is built on the projects below.

**Starship: Co-op Unleashed** is modded by **RionRage**.

Its VR mode is ported from **Starship-VR** by **SgtBilko76** (the Quest/Frame VR port of Starship), in RionRage's
edition. Up to v0.9.6.1, this fork's VR was **Star Fox 64 VR** by [RaYRoD](https://github.com/RaYRoD-TV), from the last
public source of RaYRoD-TV/StarFox64-VR. Thanks to all of them.

RionRage's pages on GitHub (`RionRage/starfox64-starship-coop` and `RionRage/Starship-VR-RionRage`) can't be found since
26 December 2026. The co-op game's history up to v1.0 is kept in this repository.

It stands entirely on the work of the Starship team and the SF64 decompilation. Huge thanks to everyone listed
below. The original Starship README is kept at [docs/STARSHIP_README.md](docs/STARSHIP_README.md), and this
repository keeps Starship's full commit history.

**Starship** by [HarbourMasters](https://www.harbourmasters.org/). Lead developers:
[SonicDcer](https://www.github.com/sonicdcer) and [Lywx](https://www.github.com/kiritodv).

Starship's special thanks:

* [ZeldaRET](https://github.com/zeldaret): for teaching the fundamental knowledge of N64 decompilation.
* [Decompals](https://github.com/decompals): for helping in the initial disassembly and decompilation of the game.
* [HM64 Team](https://github.com/harbourMasters): for creating libultraship and helping with various issues.
* [DarioSamo](https://github.com/DarioSamo): for important renderer fixes and information about the game's graphics system.
* [garrettjoecox](https://github.com/garrettjoecox): for interpolation fixes to the port.
* [inspectredc](https://github.com/inspectredc): for contributing to the [SF64 decompilation project](https://github.com/sonicdcer/sf64).
* [Lywx](https://github.com/KiritoDv): for co-developing the port as a lead and creating the [Torch](https://github.com/HarbourMasters/Torch) asset extraction system.
* [m4xw](https://github.com/m4xw): for help with audio issues in the port.
* [Malkierian](https://github.com/Malkierian): for important fixes to the port.
* [petrie911](https://github.com/petrie911): for leading the [SF64 decompilation project](https://github.com/sonicdcer/sf64).
* [Ryan-Myers](https://github.com/Ryan-Myers): for contributing to the [SF64 decompilation project](https://github.com/sonicdcer/sf64).
* [Thar0](https://github.com/Thar0): for an improved starfield that can be interpolated to any frame rate.
* [TheBoy181](https://github.com/TheBoy181): for widescreen enhancements such as level floors and an extended starfield.
* [Wiseguy](https://github.com/Mr-Wiseguy): for information about the inner workings of the N64, and help with the decompilation.

<a href="https://github.com/Kenix3/libultraship/">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="./docs/poweredbylus.darkmode.png">
    <img alt="Powered by libultraship" src="./docs/poweredbylus.lightmode.png">
  </picture>
</a>

## Legal

This project includes no copyrighted Nintendo assets and no ROM. You must provide your own legally dumped copy of
Star Fox 64; we do not condone piracy. Star Fox is a trademark of Nintendo, and this project is not affiliated with or
endorsed by Nintendo. The source code is released under [CC0 1.0](LICENSE.md), like Starship.
