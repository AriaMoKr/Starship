<h1 align="center">Starship: Co-op Unleashed + VR</h1>
<p align="center"><b>Star Fox 64 co-op with Player 1 in a VR headset and Player 2 on the monitor</b></p>
<p align="center"><i>An unofficial fork that brings RaYRoD's VR to RionRage's split-screen co-op.</i></p>

<p align="center">
  <img alt="VR" src="https://img.shields.io/badge/VR-Windows%20%2B%20OpenXR-555">
  <img alt="Status" src="https://img.shields.io/badge/status-unofficial%2C%20work%20in%20progress-orange">
</p>

<p align="center"><img src="docs/screenshots/four-players.png" alt="Four players flying into Corneria's canyon in a 2x2 grid, each with their own engine and laser colour lighting up the water" width="900"></p>

This fork joins two projects built on [Starship](https://github.com/HarbourMasters/Starship), the Star Fox 64 PC port
by HarbourMasters:

- [**Starship: Co-op Unleashed**](https://github.com/RionRage/starfox64-starship-coop) v0.9.6.1 by **RionRage**, which
  turns the whole campaign into a split-screen game for two to four players, with this fork's fixes on top.
- **Star Fox 64 VR** by [**RaYRoD**](https://github.com/RaYRoD-TV), from the last public source of
  RaYRoD-TV/StarFox64-VR (v0.1.8-test1): OpenXR VR with head tracking and motion controllers.

Player 1 flies in the headset with the motion controllers, and Player 2 flies on the monitor with a gamepad. Without a
headset it plays like Co-op Unleashed, with up to four players. This build calls itself **v0.1.8-coop1**. It was tested
with a Meta Quest 3 over Link.

> **Not a release of RionRage, RaYRoD or HarbourMasters**, and not supported by them. Please report problems with this
> build here.

> **You need your own Star Fox 64 ROM** (US 1.0 or 1.1, `.z64`). No game files are included or downloaded.

## Getting it

This fork has no downloads yet: build it from source, see [Building from source](#building-from-source). VR works on
Windows only. The installers on [Co-op Unleashed's releases page](https://github.com/RionRage/starfox64-starship-coop/releases)
are the co-op game without VR.

1. **Build it**, then start `Starship.exe` in the build's output folder.
2. **Point it at your ROM** when asked. The first launch sets the game up from it, which takes about a minute.
3. **For VR**, start your OpenXR runtime (Meta Quest Link, Air Link, Virtual Desktop or SteamVR) before the game. The
   game switches to VR when a headset is ready; `--vr` and `--novr` force a mode. [VR_README.md](VR_README.md) covers
   the motion controls, the view modes and [VR co-op](VR_README.md#vr-co-op).
4. **For co-op**, press **F1**, switch on **Split-screen co-op** in the **Co-op** menu, pick the number of players and
   plug in a controller for each of them. In VR two can play: Player 1 on the motion controllers, and a single gamepad is
   Player 2's. Without VR it's two to four players: controller 1 is Fox, controller 2 is Player 2, and so on.

**Update check:** when the game starts, it asks GitHub for this repository's releases (there are none yet), so it never
offers to install Co-op Unleashed over this build. It can be switched off in the **Co-op** menu (F1).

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

<p align="center"><img src="docs/screenshots/all-range-radar.png" alt="Katina all-range mode with each player's own radar" width="900"></p>

## Pick your screen

Press **F1** in the game and open the **Co-op** menu. Set **Players** to 2, 3 or 4; the game restarts by
itself to apply it.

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

<p align="center"><img src="docs/screenshots/three-players.png" alt="Three players in Corneria: Player 1 on top in 16:9, Players 2 and 3 below side by side" width="640"></p>

In VR, Player 1 flies in the headset and Player 2's 16:9 view fills the monitor, whatever number of players and layout
are picked. See [VR_README.md](VR_README.md#vr-co-op).

<p align="center">
  <img src="docs/screenshots/side-by-side.png" alt="Two players side by side in Corneria: Player 1 with a blue engine, Player 2 with a red one" width="640">
  <img src="docs/screenshots/over-under-16x9.png" alt="Over and under, 16:9 each" width="420">
</p>
<p align="center"><img src="docs/screenshots/two-windows.png" alt="The separate Player 2 window, ready to drag to a second monitor" width="900"></p>

## Looks: post effects, lights and stereo 3D

All optional, off by default, and for DirectX 11. VR runs on OpenGL, so they don't show in it. Press **F1** to find
them.

- **Post Effects menu.** Bloom, ambient occlusion, smoothing, sharpening, color grading and more. **Recommended look**
  turns on a tuned set in one click. None of it touches the HUD.
- **Dynamic lights.** Lasers, charge shots, bombs, explosions, engines and rings light up the ground, walls and ships
  around them.
- **Less pop-in.** In the Graphics menu, **Scenery draw distance** makes scenery appear further ahead, and **Fade in
  scenery** fades it in.
- **Stereo 3D for 3D TVs and projectors.** Side by side or top and bottom, for one to four players in one window, with
  separate depth settings for flying, the cockpit and cutscenes. It's in the **3D** menu. RionRage has only
  checked it on a normal screen so far, not on a real 3D TV.

<p align="center"><img src="docs/screenshots/four-players-city.png" alt="Four players over Corneria City with ambient occlusion, bloom and dynamic lights on" width="900"></p>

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

## Changes

See [CHANGELOG.md](CHANGELOG.md).

## FAQ

**Can you play Star Fox 64 co-op?**
The original game has no co-op campaign; it only has a versus mode. Co-op Unleashed adds one: up to three friends fly
the whole campaign with you on a split screen, as full members of the squadron.

**Is there a Star Fox 64 split-screen mode on PC?**
Yes, this is one. It runs natively on Windows 10/11 (not in an emulator), with several screen layouts: side by side,
over and under, a 2x2 grid, or separate windows for more monitors.

**Does it work on Steam Deck?**
[Co-op Unleashed](https://github.com/RionRage/starfox64-starship-coop) does: its Linux download installs it and adds it
to Steam with Proton. This fork has no downloads yet, and its VR is for Windows.

**Is it free? Do I need the game?**
It's free and open source. You need your own Star Fox 64 ROM (US version); none is included.

**Does it work with Steam Input and Xbox controllers?**
Yes. Controller N is Player N, including Steam Input pads.

**How is this different from Starship?**
[Starship](https://github.com/HarbourMasters/Starship) is HarbourMasters' native PC port of Star Fox 64 for one player.
Co-op Unleashed is built on it and adds the co-op campaign, split screen, and per-player HUDs, radars and upgrades. This
fork adds VR for Player 1. Everything Starship offers (high frame rates, widescreen, mods) still works.

## Building from source

Get this repository with its submodules:

```sh
git clone --recursive https://github.com/AriaMoKr/Starship.git
cd Starship
```

Then, in that folder, build it the same way as Starship: follow [docs/BUILDING.md](docs/BUILDING.md) from the step after
cloning. That guide is Starship's own, and the clone commands in it fetch HarbourMasters' Starship, which has neither
co-op nor VR.

The changes to libultraship are kept as patches: RaYRoD's VR changes in `patches/libultraship-vr.patch`, the Co-op
Unleashed changes in `patches/libultraship-coop-unleashed.patch`, and this fork's VR co-op changes in
`patches/libultraship-vr-coop.patch`. CMake applies all three, in that order, to the `libultraship` submodule when you
configure. On Windows it also installs the OpenXR loader through vcpkg.

[tests/](tests/README.md) has an automatic test that flies every level twice, with another renderer, window and sound the
second time, and names the first difference. Co-op over the internet will depend on every PC playing the same game.

This fork's version label is in `properties.h.in`. `packaging\make-release.ps1` makes Co-op Unleashed's installers and
hasn't been adapted to this fork. The in-game update check reads this repository's releases (`COOP_GITHUB_REPO` in
`include/coop_version.h`) and offers only a release tagged newer than `v` + `COOP_VERSION` (now `v0.9.6.1`).

## Credits

This fork's VR co-op is built on the projects below.

**Starship: Co-op Unleashed** is modded by **RionRage**.

It stands entirely on the work of the Starship team and the Star Fox 64 decompilation. Huge thanks to everyone listed
below. The original Starship README is kept at [docs/STARSHIP_README.md](docs/STARSHIP_README.md), and this
repository keeps Starship's full commit history.

**Starship** by [HarbourMasters](https://www.harbourmasters.org/). Lead developers:
[SonicDcer](https://www.github.com/sonicdcer) and [Lywx](https://www.github.com/kiritodv).

**Star Fox 64 VR** by [RaYRoD](https://github.com/RaYRoD-TV): the OpenXR VR layer and its libultraship changes, from
the last public source of RaYRoD-TV/StarFox64-VR. RaYRoD's README is kept at [docs/VR_README.md](docs/VR_README.md).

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
