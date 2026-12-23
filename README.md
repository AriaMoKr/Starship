<h1 align="center">Starship: Co-op Unleashed</h1>
<p align="center"><b>Star Fox 64 co-op for PC: VR + split screen + 3D at the same time, up to 4 players on ONE PC</b></p>
<p align="center"><i>Up to four pilots. One epic campaign. One PC.</i></p>

<p align="center">
  <a href="https://github.com/RionRage/starfox64-starship-coop/releases/latest"><img alt="Latest release" src="https://img.shields.io/github/v/release/RionRage/starfox64-starship-coop?include_prereleases&label=download&color=4c8bf5"></a>
  <img alt="Platforms" src="https://img.shields.io/badge/platforms-Windows%20%7C%20Steam%20Deck%20%7C%20Linux-555">
  <img alt="Version" src="https://img.shields.io/badge/v1.0-2D%20%2F%203D%20%2F%20VR%20combo-orange">
</p>

<p align="center"><img src="docs/screenshots/four-players.png" alt="Four players flying into Corneria's canyon in a 2x2 grid, each with their own engine and laser colour lighting up the water" width="900"></p>

**Starship: Co-op Unleashed** lets you play **Star Fox 64 co-op on PC**: local split screen for two, three or four
players through the whole campaign, free, on Windows, Steam Deck and Linux. Your friends fly the entire game with you,
alongside Falco, Slippy and Peppy: every planet, every boss and every branching route. It's
built on [Starship](https://github.com/HarbourMasters/Starship), the Star Fox 64 PC port by HarbourMasters, and
modded by **RionRage**.

> **You need your own Star Fox 64 ROM** (US 1.0 or 1.1, `.z64`). No game files are included or downloaded.

**Project page:** [rionrage.github.io/starfox64-starship-coop](https://rionrage.github.io/starfox64-starship-coop/)

## NEW in v1.0: VR and split screen at the same time

**One pilot in a VR headset, up to three more on the monitor, all on one PC, all in the same mission.**

- **Real VR, not a flat screen in a headset.** The whole game is 3D with the headset's own field of view, hand-tuned
  depth for flying, the cockpit and cutscenes, the HUD on a virtual screen, and the stars and sun infinitely far away.
  Ported from the [Starship-VR](https://github.com/RionRage/Starship-VR-RionRage) Frame edition by SgtBilko76 and
  RionRage.
- **The same gorgeous picture in both.** Lights, fog, clouds, ambient occlusion and every post effect are worked out for
  each eye, so the headset looks exactly like the monitor.
- **Everyone has their own controller.** The VR controllers are Player 1 (Steam Frame, Meta Touch or Pico: right grip
  boosts, left grip brakes); gamepads are Players 2 to 4 on the monitor, in any co-op layout.
- **It just works.** Start SteamVR with your headset on, then the game: it goes into VR by itself. Without SteamVR it's
  plain co-op on the monitor, and it never starts SteamVR on its own.
- **Stays smooth.** Auto resolution lowers the monitor's resolution if it drops below 60 frames a second, and leaves the
  headset alone. Frame smoothing runs on the monitor too.
- **Every view 16:9** if you like: any layout, even three players in one window.
- **Stereo 3D for 3D TVs** is still in the 3D menu, for the monitor without a headset.

## Download and play

| | Download | How to install |
|---|---|---|
| **Windows 10 / 11** | [**Starship-Coop-Unleashed-Setup.exe**](https://github.com/RionRage/starfox64-starship-coop/releases/latest/download/Starship-Coop-Unleashed-Setup.exe) | Run it, pick your ROM, click **Install**. It can add the game to Steam for you. No admin rights needed. |
| **Steam Deck / Linux** | [**Starship-Coop-Unleashed-SteamDeck-Linux.tar.gz**](https://github.com/RionRage/starfox64-starship-coop/releases/download/v0.9.0/Starship-Coop-Unleashed-SteamDeck-Linux.tar.gz) | In Desktop Mode, extract it and double-click `install.sh`. It adds the game to Steam (with Proton) so you can play from Game Mode. (This is still v0.9.0; a newer Steam Deck package is coming.) |

1. **Install** with the download for your system.
2. **Point it at your ROM** when asked. The first launch sets the game up from it, which takes about a minute.
3. **Plug in a controller for each player**, press **F1**, and in the **Co-op** menu pick the number of players (2, 3
   or 4). Controller 1 is Fox, controller 2 is Player 2, and so on. Steam Input pads work automatically.

Windows may say the installer is from an unknown publisher: click **More info**, then **Run anyway**.

**Updates are automatic.** When a new version comes out, the game asks you at startup. Say yes, and it downloads the
update, installs it and starts again. Your settings, saves and game data are kept. On Steam Deck it opens the download
page instead.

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
  a life.
- **Tougher enemies, if you want them.** The **Enemy health** option makes enemies and bosses take 2, 3 or 4 times as
  many hits, for bigger groups. Health bars look the same; they just go down more slowly. **Normal** is the original
  game.
- **Independent Flight Controls (experimental, off by default).** On rails in an Arwing, boosting moves only you ahead
  and braking lets only you drop back, within limits, and you glide back into formation afterwards. Enemies, radio and
  scripted events still follow the team. Everyone regroups for boss fights. It takes effect right away.

<p align="center"><img src="docs/screenshots/all-range-radar.png" alt="Katina all-range mode with each player's own radar" width="900"></p>

## Pick your screen

Press **F1** in the game and open the **Co-op** menu. Set **Players** to 2, 3 or 4; the change applies when the next
level starts.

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

<p align="center">
  <img src="docs/screenshots/side-by-side.png" alt="Two players side by side in Corneria: Player 1 with a blue engine, Player 2 with a red one" width="640">
  <img src="docs/screenshots/over-under-16x9.png" alt="Over and under, 16:9 each" width="420">
</p>
<p align="center"><img src="docs/screenshots/two-windows.png" alt="The separate Player 2 window, ready to drag to a second monitor" width="900"></p>

## Looks: post effects, lights and stereo 3D

All optional, off by default, and for DirectX 11. Press **F1** to find them.

- **Post Effects menu.** Bloom, ambient occlusion, smoothing, sharpening, color grading and more. **Recommended look**
  turns on a tuned set in one click. None of it touches the HUD.
- **Dynamic lights.** Lasers, charge shots, bombs, explosions, engines and rings light up the ground, walls and ships
  around them.
- **Less pop-in.** In the Graphics menu, **Scenery draw distance** makes scenery appear further ahead, and **Fade in
  scenery** fades it in.
- **Stereo 3D for 3D TVs and projectors.** Side by side or top and bottom, for one to four players in one window, with
  separate depth settings for flying, the cockpit and cutscenes. It's in the **3D** menu. It has only been checked on
  a normal screen so far, not on a real 3D TV, so please
  [report anything that looks wrong](https://github.com/RionRage/starfox64-starship-coop/issues).

<p align="center"><img src="docs/screenshots/four-players-city.png" alt="Four players over Corneria City with ambient occlusion, bloom and dynamic lights on" width="900"></p>

Everything else from Starship is still here: high frame rates with smooth interpolation, widescreen, custom mods,
enhancements and cheats.

## Accessibility and comfort

- **No setup to learn:** one installer, an optional ROM picker, and an optional Steam shortcut.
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
Yes. The Linux download installs it and adds it to Steam with Proton, so you can play from Game Mode with more
controllers.

**Is it free? Do I need the game?**
It's free and open source. You need your own Star Fox 64 ROM (US version); none is included.

**Does it work with Steam Input and Xbox controllers?**
Yes. Controller N is Player N, including Steam Input pads.

**How is this different from Starship?**
[Starship](https://github.com/HarbourMasters/Starship) is HarbourMasters' native PC port of Star Fox 64 for one player.
Co-op Unleashed is built on it and adds the co-op campaign, split screen, per-player HUDs, radars and upgrades, and
automatic updates. Everything Starship offers (high frame rates, widescreen, mods) still works.

## Building from source

Build it the same way as Starship: see [docs/BUILDING.md](docs/BUILDING.md). The Co-op Unleashed changes to
libultraship are kept in `patches/libultraship-coop-unleashed.patch`. CMake applies it automatically to the
`libultraship` submodule when you configure.

[tests/](tests/README.md) has an automatic test that flies every level twice, with another renderer, window and sound the
second time, and names the first difference. Co-op over the internet will depend on every PC playing the same game.

To make the release downloads, build the Release configuration, then run:

```powershell
powershell -ExecutionPolicy Bypass -File packaging\make-release.ps1
```

The version comes from `include/coop_version.h`. Tag the GitHub release `v<version>` (for example `v0.9.6`) and attach
both files from `dist\`. The in-game update check looks for the newest tag.

## Credits

**Starship: Co-op Unleashed** is modded by **RionRage**.

The VR mode is ported from **Starship-VR** by **SgtBilko76** (the Quest/Frame VR port of Starship), in RionRage's
edition ([Starship-VR-RionRage](https://github.com/RionRage/Starship-VR-RionRage)). Thanks to **Aria**
([AriaMoKr](https://github.com/AriaMoKr)) for co-op fixes (Retry, the uninstaller, safe updates and more) and for
pairing VR with co-op first.

It stands entirely on the work of the Starship team and the Star Fox 64 decompilation. Huge thanks to everyone listed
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
