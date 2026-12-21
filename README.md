<h1 align="center">Starship: Co-op Unleashed</h1>
<p align="center"><b>Star Fox 64 — Two-Player Campaign Co-op</b></p>
<p align="center"><i>Two pilots. One epic campaign.</i></p>

<p align="center">
  <a href="https://github.com/zuagamer-hash/starfox64-starship-coop/releases/latest"><img alt="Latest release" src="https://img.shields.io/github/v/release/zuagamer-hash/starfox64-starship-coop?include_prereleases&label=download&color=4c8bf5"></a>
  <img alt="Platforms" src="https://img.shields.io/badge/platforms-Windows%20%7C%20Steam%20Deck%20%7C%20Linux-555">
  <img alt="Status" src="https://img.shields.io/badge/status-public%20beta-orange">
</p>

<p align="center"><img src="docs/screenshots/side-by-side.png" alt="Player 1 (blue exhaust) and Player 2 (red exhaust) flying through Corneria side by side" width="900"></p>

**Starship: Co-op Unleashed** turns the whole Star Fox 64 campaign into a two-player adventure. Player 2 takes Falco's
place in the squadron and flies the entire game with you: every planet, every boss and every branching route. It's
built on [Starship](https://github.com/HarbourMasters/Starship), the Star Fox 64 PC port by HarbourMasters, and
modded by **RionRage**.

> **You need your own Star Fox 64 ROM** (US 1.0 or 1.1, `.z64`). No game files are included or downloaded.

> **This branch: VR, work in progress.** It merges RaYRoD's OpenXR VR layer (from the last public source of
> RaYRoD-TV/StarFox64-VR) into Co-op Unleashed. The goal is Player 1 in a VR headset and Player 2 on the monitor;
> split-screen co-op and VR don't work together yet. `--vr` and `--novr` force a mode; with neither, the game switches
> to VR when a headset is ready. RaYRoD's README, with the motion controls and view modes, is in
> [docs/VR_README.md](docs/VR_README.md).

## Download and play

| | Download | How to install |
|---|---|---|
| **Windows 10 / 11** | [**Starship-Coop-Unleashed-Setup.exe**](https://github.com/zuagamer-hash/starfox64-starship-coop/releases/latest/download/Starship-Coop-Unleashed-Setup.exe) | Run it, pick your ROM, click **Install**. It can add the game to Steam for you. No admin rights needed. |
| **Steam Deck / Linux** | [**Starship-Coop-Unleashed-SteamDeck-Linux.tar.gz**](https://github.com/zuagamer-hash/starfox64-starship-coop/releases/latest/download/Starship-Coop-Unleashed-SteamDeck-Linux.tar.gz) | In Desktop Mode, extract it and double-click `install.sh`. It adds the game to Steam (with Proton) so you can play from Game Mode. |

1. **Install** with the download for your system.
2. **Point it at your ROM** when asked. The first launch sets the game up from it, which takes about a minute.
3. **Plug in two controllers** and start a new game. Controller 1 is Fox and controller 2 is Player 2. Steam Input
   pads 1 and 2 work automatically.

Windows may say the installer is from an unknown publisher: click **More info**, then **Run anyway**.

**Updates are automatic.** When a new version comes out, the game asks you at startup. Say yes, and it downloads the
update, installs it and starts again. Your settings, saves and game data are kept. On Steam Deck it opens the download
page instead.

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

- **No setup to learn:** one installer, an optional ROM picker, and an optional Steam shortcut.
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

Build it the same way as Starship: see [docs/BUILDING.md](docs/BUILDING.md). The Co-op Unleashed changes to
libultraship are kept in `patches/libultraship-coop-unleashed.patch`, and RaYRoD's VR changes to it in
`patches/libultraship-vr.patch`. CMake applies both automatically to the `libultraship` submodule when you configure,
the VR patch first. On Windows it also installs the OpenXR loader through vcpkg.

To make the release downloads, build the Release configuration, then run:

```powershell
powershell -ExecutionPolicy Bypass -File packaging\make-release.ps1
```

The version comes from `include/coop_version.h`. Tag the GitHub release `v<version>` (for example `v0.9.0`) and attach
both files from `dist\`. The in-game update check looks for the newest tag.

## Credits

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
