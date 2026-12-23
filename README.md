<h1 align="center">Starship: Co-op Unleashed + VR</h1>
<p align="center"><b>Star Fox 64 co-op with Player 1 in a VR headset and Player 2 on the monitor</b></p>
<p align="center"><i>An unofficial fork that brings RaYRoD's VR to RionRage's two-player co-op.</i></p>

<p align="center">
  <img alt="VR" src="https://img.shields.io/badge/VR-Windows%20%2B%20OpenXR-555">
  <img alt="Status" src="https://img.shields.io/badge/status-unofficial%2C%20work%20in%20progress-orange">
</p>

<p align="center"><img src="docs/screenshots/side-by-side.png" alt="Player 1 (blue exhaust) and Player 2 (red exhaust) flying through Corneria side by side" width="900"></p>

This fork joins two projects built on [Starship](https://github.com/HarbourMasters/Starship), the Star Fox 64 PC port
by HarbourMasters:

- [**Starship: Co-op Unleashed**](https://github.com/RionRage/starfox64-starship-coop) v0.9.0 by **RionRage**, which
  turns the whole campaign into a two-player game, with this fork's fixes on top.
- **Star Fox 64 VR** by [**RaYRoD**](https://github.com/RaYRoD-TV), from the last public source of
  RaYRoD-TV/StarFox64-VR (v0.1.8-test1): OpenXR VR with head tracking and motion controllers.

Player 1 flies in the headset with the motion controllers, and Player 2 flies on the monitor with a gamepad. Without a
headset it plays like Co-op Unleashed. This build calls itself **v0.1.8-coop1**. It was tested with a Meta Quest 3
over Link.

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
4. **Plug in a gamepad for Player 2.** In VR, Player 1 flies on the motion controllers and a single gamepad is
   Player 2's. Without VR, controller 1 is Fox and controller 2 is Player 2.

**Update check:** when the game starts, it asks GitHub for this repository's releases (there are none yet), so it never
offers to install Co-op Unleashed over this build. It can be switched off in the **Co-op** menu (F1).

## What makes it co-op

- **The full campaign, together.** Player 2 replaces Falco in every mission, cutscene and branching path.
- **Every pilot is a real player.** Each player has their own laser upgrades, smart bombs, shields, lock-on reticle
  and HUD. Pick-ups go to whoever grabs them. Upgrades carry over from level to level and only reset when you die.
- **Shared pace, fair for both.** On-rails levels move at one speed. Either player can boost, brake or somersault, and
  the other flies along. Ships gently bump instead of hurting each other.
- **One team score.** Hits by both players count toward the score and the hit-bonus multiplier. The world map keeps
  your best score for each planet, even when you replay it.
- **All-range battles your way.** In all-range mode, players can shoot each other for half damage, but can't lock on
  to each other. Each player has their own radar, and Player 2 is purple on it.
- **Blue and red, NES style.** Player 1's engine burns blue and Player 2's burns red, so you can always tell who's who.
- **Retry the smart way.** Choosing **Retry** from the pause menu takes you both back to the world map, without losing
  a life. On Venom, the level restarts on the spot instead.

<p align="center"><img src="docs/screenshots/all-range-radar.png" alt="Katina all-range mode with each player's own radar" width="900"></p>

## Pick your screen

Press **F1** in the game and open the **Co-op** menu.

| Layout | Best for |
|---|---|
| **Side by side (4:3)** | The classic look: two full 4:3 screens next to each other. |
| **Over and under (widescreen)** | Big TVs: Player 1 on top, Player 2 below, each as wide as the screen. |
| **Over and under (16:9 each)** | Two proper 16:9 pictures, one above the other. |
| **Separate window for Player 2** | Two monitors: drag Player 2's 16:9 window to the second screen. Double-click it, or press F11 in it, for full screen. |

In VR, Player 1 flies in the headset and Player 2's 16:9 view fills the monitor, whatever layout is picked. See
[VR_README.md](VR_README.md#vr-co-op).

<p align="center">
  <img src="docs/screenshots/over-under-16x9.png" alt="Over and under, 16:9 each" width="420">
</p>
<p align="center"><img src="docs/screenshots/two-windows.png" alt="The separate Player 2 window, ready to drag to a second monitor" width="900"></p>

Everything else from Starship is still here: high frame rates with smooth interpolation, widescreen, custom mods,
enhancements and cheats.

## Accessibility and comfort

- **No setup to learn:** pick your ROM on the first start, and play.
- **Controller-first:** both players use gamepads, including through Steam Input, and the F1 menu works with a
  controller or the Steam Deck touchscreen.
- **Play it your way:** Starship's options for frame rate, resolution, texture filtering, HUD and cheats (infinite
  lives, invincibility and more) all work in co-op, so newer players can keep up.
- **Readable at a glance:** separate HUDs, separate radars and color-coded engines for each pilot.
- Turn off split screen at any time in the Co-op menu to play the original one-player game.

## Controls

| | Default |
|---|---|
| Player 1 | Controller 1 (or keyboard: X fire, C bomb, Z bank, WASD steer, Space pause) |
| Player 2 | Controller 2 |
| Menu | F1 |
| Full screen | F11 |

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

This fork's version label is in `properties.h.in`. `packaging\make-release.ps1` makes Co-op Unleashed's installers and
hasn't been adapted to this fork. The in-game update check reads this repository's releases (`COOP_GITHUB_REPO` in
`include/coop_version.h`) and offers only a release tagged newer than `v` + `COOP_VERSION` (now `v0.9.0`).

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
