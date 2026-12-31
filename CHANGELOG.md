# Changelog

## Not released yet

- **The short name:** the apps' messages and the heading of the marker sheets say "SF64" now, as the project page does. The
  markers themselves are the same, so sheets that are already printed stay valid.
- **Handhelds with a gamepad of their own:** L2 and R2 now brake and boost on Android devices where they are plain buttons, such
  as the Anbernic RG353V. Until now they did nothing there.

## v1.6 - AriaMoKr's fork (December 2026)

- **AR on phones and tablets:** the flights through Corneria and Meteo stand on your own table, as a miniature in the picture of the
  device's camera. Until now only the Quest 3 had that. Switch it on in the menu under "AR", point the camera at the table, and tap where
  the game should stand. You can walk around it, or put the device on a stand and fly with a gamepad. When the table gets out of sight,
  the game waits. It needs Google Play Services for AR (ARCore), which most newer devices have or can get from Google Play. The camera's
  picture stays on the device. With the printed markers of the live view on the table, the miniature stays in its place to a few
  millimeters, and the next time it's back there by itself.
- **One table for several players:** in a game together the miniature is there now, too, with everybody's ships in it. With the printed markers
  on the table it stands at the same place for a Quest 3 and for phones and tablets with AR. Whoever moves it, moves it for all, and the next
  time you play together there it goes back to its place. (Corneria's boss stays behind the window, or on the screen.)

## v1.5 - AriaMoKr's fork (December 2026)

- **The game as an app for Android phones and tablets,** without a headset, for Android 10 and newer. It makes its game data from your
  own ROM on the device itself. You play with a gamepad, or by touch: the left thumb steers, the right one has the laser, bombs, boost
  and brake, and a short tap on "Roll" does a barrel roll. Outside of the flight the buttons say what they do then: "Skip", "OK",
  "Back". They go as soon as you use a gamepad. The menu is made for fingers and works with a gamepad, too, and the game waits for you
  when you switch to another app. On a phone or tablet you can also play together with friends in your home network, at PCs or with a
  Quest 3. How well it runs depends on the device; the resolution goes down by itself when it's too slow.
- **The first start is much shorter:** reading your ROM takes about a quarter of the time (on one PC 12 seconds instead of 47).
- **Co-op: Players 2 to 4 get what only Player 1 had,** in split screen and over the network:
  - The arrows at the edge of the picture show each player where the boss is (on Corneria and in Sector Y) and where the way goes on.
    Player 1's arrow to the boss went by somebody else's view.
  - When a target is gone, everybody's lock-on mark goes with it. Enemies in the open levels dodge everybody's lock-on.
  - Meteo's small rocks and Aquas's bubbles come up around all players.
  - On Zoness it gets dark for whoever is under water, not for everybody as soon as Player 1 is.
  - Titania's ground no longer covers the shadows of the others' tanks for moments.
  - In the open levels "HIT +2" and the like fly along with whoever looks at them, and don't drift away.
  - What is flat faces everybody: Titania's cacti, Solar's rocks, the splashes on Zoness, the glow of Sector Y's boss, and what Andross's
    brain throws. From the side there was little to see of them.
- **Co-op: the heat on Solar wears down every ship,** each by how low it flies. It was only Player 1's. The ships share the heat: with
  two of them, each loses its shields half as fast as one alone, because everybody needs silver rings now. Over the network you hear
  the alarm of your own ship.
- **Co-op:** ships get dark again under bridges and under Corneria's carrier, and hovering tanks stir up dust. With four players,
  Player 1's last explosion in the open levels is as big as when playing alone, and the third and fourth gamepad no longer set off
  tools of the game's makers on the final bill and in the ending. A new ship no longer starts with a wing blinking red when the one
  before it was shot down by a hit on a wing.
- **Post effects work without anti-aliasing, too,** when you play alone or in versus mode: there they did nothing. So do the scanlines
  over split screen. In versus mode all four players get the effects now, not only Player 1.
- **Playing together, in training:** everybody sees through Player 1's eyes there, but only Player 1 heard the pick-ups, lock-ons and
  alarms. Now everybody does.
- **Playing together:** everybody needs v1.5. Two games with the same version number can only join each other if they were built from
  the same sources, too. This matters for test versions; those of one release always fit together.
- **Windows:** the question about a newer version says what Yes does: it opens the download page, where you get the zip. In the
  details of `Starship.exe` stands this version's number, not 2.0.0, and Windows calls the game by its name when it asks whether it
  may be reached from the network.
- **Linux:** the VR menu is gone, as there's no VR there. The log is no longer cut short when the game starts itself again.
- **The lists of other people's work** name everything that's in the downloads, now also for the tablet's app.

## v1.4 - AriaMoKr's fork (December 2026)

- **Play together in the home network,** everybody at a device of their own, with their own view on the whole screen and
  the sound as they hear it from their own ship: Co-op > Play over the network. One player waits for friends, the others find
  the game by themselves, and everybody starts together at the title screen. Up to four players; Windows and Linux can be
  mixed. The host's settings, cheats and save file count for everybody. In a normal home network the buttons answer as quickly
  as when you play alone.
- **A Quest 3 can play together with PCs,** without a PC of its own: whoever wears it is Player 1 and waits for the others.
- **Windows: Xbox controllers that stayed silent work now.** On some PCs the game knew of the controller, but none of its
  presses arrived. It asks for them in another way now (XInput). If a PlayStation or Switch gamepad is there as well, the Xbox
  controller is Player 1 now. The log also names the gamepads that the game knows of.
- **Macbeth:** when the train got past the end of its track, the game went on with numbers that nobody had set. Now the track
  goes on straight.
- **Co-op: Players 2 to 4 see their own surroundings.** In the open levels, such as Katina, the ground was missing under them when
  Player 1 was in another part of the level. Planets were missing in their sky or stood where none belongs, their stars tipped
  with Player 1's ship, and trees and houses showed them their empty sides. This was so in split screen, too.
- **Co-op: whoever flies in the cockpit view is a ship for the others.** They saw a cockpit fly about in its place. And there's a
  pilot in everybody's ship.
- **Co-op:** a hit flashes on the ship that was hit, not on everybody's when it was Player 1's. "HIT +2" and the like no longer
  vanish because somebody looks elsewhere. On the radar only your own mark blinks. With four players, lasers have their own
  shapes and colours again, and smoke no longer vanishes when Player 4 shoots.
- **Co-op on one PC:** Player 1's engine no longer sounds too low, or off to the side, when others fly along.
- **Co-op: sounds end when they should.** For Players 2 to 4 the noise of a ship that was shot down went on for 18 seconds into the
  next life, the splashing went on over the land, and a tank's jets through the closing scene. And when several ships skim the
  water, each of them splashes.
- **Linux:** the game starts on systems without libOpenGL, too, such as a plain Ubuntu or Debian desktop. When the number of
  players changes, it starts again by itself, as on Windows. And save states (F5 and F7) work there.

## v1.3 - AriaMoKr's fork (December 2026)

All of this is about the app for the Quest 3 and the one for the tablet, which belong together: update both. The game on the PC
plays as in v1.2.

- **Live view on a tablet: videos have the game's sound,** in time with the picture. (In a pause the game is silent.)
- **Live view: a hand in front of the miniature stays in front of it,** so somebody can touch a ship for a photo. The tablet
  finds bare hands in its camera's pictures by itself. "Hands" switches that off.
- **Live view: smoother.** Beside Google's AR service the camera of a Galaxy Tab S7 now gives 28 to 30 pictures a second, where it
  gave 25. For that they are 16:9 there. "Other camera" still has the taller ones.
- **Live view:** the tablet may stand in the middle of the level's way. Cliffs and buildings between it and the ship are
  lowered there, so that they no longer fill its picture.
- **Live view:** the green aiming frames are only for the player now, and the patch over a marker no longer covers a hand that
  lies on it, or slips off when the marker is seen from the side.
- **Live view:** photos and videos are upright when the tablet is held upright.
- **For whoever builds it:** GitHub builds both apps for a release, too, and signs them with the repository's own key. See
  [android/README.md](android/README.md#building).

## v1.2 - AriaMoKr's fork (December 2026)

- **AR on the Quest 3: Meteo is a miniature, too.** Its asteroids float all around your table, and its boss flies in over
  your head. The warp zone plays in the window.
- **In the miniatures,** explosions and flames face your eyes, wherever they are beside you.
- **Pictures from outside:** you, your room and the miniature in one picture. A phone or tablet beside the table takes the
  photo, and a tool on a PC adds the miniature as seen from there. See [android/README.md](android/README.md).
- **A live view on a tablet, as an extra download (Starship Live View):** while you play in AR, somebody else can look
  at your table through a tablet, carry it around, and sees you, your room and the miniature in one picture, for photos
  and videos too. It's a small app of its own, for Android 10 and newer. The headset and the tablet find each other's
  place by four printed markers on the table, with their cameras. If the tablet has Google Play Services for AR, that
  follows it through the room, and the miniature stays while no marker is to be seen. See
  [android/README.md](android/README.md).
- **Stopping for a picture:** in the app for the Quest 3, Y stops the game exactly as it is, without the pause screen, and
  lets it go on. Meanwhile the grips move the miniature, and X hides it, to see the tablet with the live view. It stays hidden
  when the game goes on, until you press X again. ROB and the radio calls are on X alone there.
- **Fixed: the ground's pattern in VR.** At more than 60 pictures a second it was in the wrong place in some of them, which
  made it shake a little in flight and flicker while the game was paused.

## v1.1 - AriaMoKr's fork (December 2026)

The first version of this fork: RionRage's v1.0 with everything listed below. The versions before it, down to v0.9.0, are
RionRage's.

### New
- **An app for the Quest 3 itself**, without a PC, for one player. In test flights on the headset it kept 72 pictures a
  second in every level. See [android/README.md](android/README.md).
- **SF64 in your own room (AR)**, in that app: you fly through Corneria as a miniature on your table, the fight with
  its boss Granga included, and everything else plays in a 3D window in the room. It's off until you switch it on in the
  headset's menu.
- **VR starts by itself without SteamVR too**, for example with a Quest over Link.
- **The headset's menu** opens when you hold the left stick down for half a second. Before, a click was enough, and that
  happens easily while steering. Whoever flies alone pauses meanwhile.
- **Quicker drawing**, and less work for the frame smoothing.
- **Small things:** START skips a level's intro even on a fresh save, the level select also works with the stick, and
  laptops with two graphics chips use the fast one.

### Fixed
- **Crashes:** Macbeth's boss could end the game, mostly when it wasn't beaten by the end of the track, and split screen
  crashed on rare occasions.
- **Co-op:** Much of the enemy fire, and the hazards on Meteo, Solar and in the Andross fight, only hit Player 1. Now
  they hit everyone, and most enemies aim at the closest player.
- In all-range levels, shots and effects no longer vanish when only some of the players can see them.
- On Sector Y every player's final hit on the boss counts, and so do the extra lives that Players 2 to 4 earn.
- Ships that wait to come back no longer stop the others' shots.
- Anti-aliasing works in the players' views, and OpenGL no longer draws them blurred and too bright.
- With co-op off, Player 2's gamepad works in Versus.
- **VR:** The menus in the headset stay open, and Reset and Quit ask first. Granga no longer lies in the air until his
  fight begins.
- At 72 and 90 pictures a second, Auto resolution no longer lowers the headset's picture although all is well.
- Stars no longer flash by right in front of you.
- **Folders with letters like ü or Ł:** On Windows the game didn't start from them and didn't find a ROM in them.
- **Settings** aren't lost any more if the game or the power ends while they're being saved.
- On Windows a terminal window no longer opens at every start, only while a ROM is being read.
- **Linux:** The download finds what it needs to read a ROM. Before, the game crashed at its first start. It also builds
  on Linux and macOS again.
- Mistakes of the original game and the port: Peppy no longer flies inside Fox's ship at the end of Katina, for example,
  and shots that were just ending on Aquas and Zoness no longer hit from any distance.

## v1.0 - 2D/3D/VR Combo (23 December 2026)

**VR and split screen at the same time, on one PC.** One pilot flies SF64 in a VR headset while up to three
friends fly with them on the monitor. Everything since v0.9.6.1.

### New
- **VR + co-op on one PC** (Windows, OpenXR / SteamVR). The headset player is Player 1 and flies with the VR
  controllers; gamepads are Players 2 to 4 on the monitor, laid out with the co-op layouts for one fewer player.
  With nobody else playing, the monitor shows the headset's view.
  - Real 3D in the headset, ported from the Starship-VR Frame edition by SgtBilko76 and RionRage: the whole game is
    3D with the headset's own field of view, the HUD, menus and briefings sit on a virtual screen, and the stars, the
    sun, the backdrops and the planet in the title intro are infinitely far away.
  - The same picture as the monitor: lights, fog, clouds, ambient occlusion and the other post effects are worked out
    for each eye.
  - Hand-tuned 3D for flying, the cockpit view and cutscenes, with a deeper setting for the Great Fox shot in the title
    intro. Keep the horizon level, see-through cockpit glass, and a menu panel in the headset (left stick click).
  - Steam Frame controllers (Meta Touch and Pico too): A laser, B bomb, triggers or bumpers roll, right grip boost,
    left grip brake, right stick click for the cockpit view.
  - VR menu: start mode, HUD size, refresh rate (72 to 144 Hz), level horizon, cockpit glass, resolution scale.
  - Starts by itself: with SteamVR running and a headset on, the game goes into VR; otherwise it stays on the monitor
    and never starts SteamVR. "Start in VR" (Auto / Always / Never) and the --vr / --novr options choose for you.
  - The monitor gets frame smoothing while the headset is in use.
- **Auto resolution** (Graphics menu, on by default): if the game window drops below 60 frames a second, its resolution
  goes down a little at a time until it's back at 60, no lower than 720p. Your Internal Resolution setting isn't
  changed. In VR the headset stays sharp and smooth; its resolution only goes down if the monitor is already at 720p.
- **Every view 16:9** (Co-op menu, off by default): every player gets a 16:9 view in any layout, including three players
  in one window.

### Fixed
- Buildings and scenery no longer vanish early for players flying far out to the sides; the culling now goes by the
  nearest player, not just Player 1.
- Retry on the world map can restart Venom's levels on the spot, and A on the Retry map no longer opens the menu for a
  finished level (from Aria's co-op fork).
- The uninstaller only removes what the installer and the game put there, not other files in the folder, and the Steam
  Deck uninstaller keeps your saves unless you clearly say otherwise (Aria).
- Downloaded updates are checked against GitHub's checksum before they run, and a release without a title no longer
  crashes the update check (Aria).

## v0.9.6.1 Public Beta (22 December 2026)

Controller fixes. Everything else is the same as v0.9.6.

### Fixed
- **Controllers for Players 2, 3 and 4 no longer go dead.** When Windows announced the connected controllers again (when
  another one was switched on or off at a bad moment, for example), those players' controllers could stop controlling
  anything until they were reconnected.
- **Whoever is flying keeps their ship when another controller joins.** If a level was started with one controller,
  switching on a second one could hand Player 1's ship to the newcomer. New controllers now always get a free player.
- A controller that can't be opened, or has no name, can't crash the game any more, and controllers that are switched
  off are let go properly.

## v0.9.6 Public Beta (21 December 2026)

Everything since v0.9.5 first came out on 20 December.

### New
- **Every shot in its player's engine colour.** In co-op, each player's lasers (at every strength, the hyper laser
  included), muzzle flashes, Landmaster shots, the charge building up on the nose, the charge shot and its burst are
  all a lighter version of that player's engine colour: Player 1 blue, Player 2 red, Player 3 green, Player 4 gold.
  Their lights use the same colour. Single player keeps the stock green.
- **Charge shot lights of their own** (Post Effects > Dynamic lights > Shots): "Charge shots" and "Charge shot
  bursts" each have their own brightness and spread, apart from the lasers. A burst's light grows with the burst and
  fades with it.
- **Stereo 3D for 3D TVs and projectors** (3D menu, off by default, DirectX 11). Side by side or top and bottom, with
  a switch to swap the eyes. Works with one to four players in one window. The two-player layout can be picked in the
  3D menu too.
  - Flying, the cockpit view and cutscenes each have their own 3D strength and screen distance.
  - The HUD floats at its own depth. Stars, planets and the sun are far away, with the lens flares between the sun and
    you. The title and ending scenes are in 3D too; menus and the map stay at the screen.
  - Post effects are worked out for each eye, so ambient occlusion and lights stay on the surfaces they belong to.
  - The menus show in both eyes, and the mouse works in either half. Extra player windows aren't in 3D.
  - Ground flicker fix for roads and markings, on by itself in 3D.
  - Checked by comparing the two eyes' pictures on a normal screen, not yet on a real 3D TV.
- **Side by side (16:9 each)**: a new two-player layout with two 16:9 pictures next to each other. Over and under
  (16:9 each) is still there. Pick it in the Co-op menu or the 3D menu.
- **Scenery draw distance** slider (Graphics menu, 100% to 400%) and **Fade in scenery** option, for less pop-in in
  on-rails levels. Both were added to the v0.9.5 download on 21 December, a day after it came out, so anyone who
  installed v0.9.5 on the first day gets them now. They're described in full under v0.9.5 below.

### Changed
- **Player lasers in co-op have new colours.** They were green, red, cyan and gold, and purple for everyone with the
  hyper laser. Now they're blue, red, green and gold, like the engines, and the hyper laser keeps its player's colour.

### Fixed
- **Ambient occlusion no longer puts a mottled grey over big flat walls** (the battleships in Sector Y, for one), or a
  dark strip where a wall meets the edge of the picture.
- **Lights hit the right side of walls and floors that run along your line of sight.** Some were lit as if they faced
  away, differently for each player.

## v0.9.5 Public Beta (20 December 2026)

The last big step before 1.0: co-op for three and four players, plus a full QA pass.

### New

- **3 and 4 players.** Set **Players** to 2, 3 or 4 in the Co-op menu (F1). It applies when the next level starts.
  - Each player has their own lasers, bombs, shields, HUD and lock-on.
  - Every player has a radar color: Player 2 purple, Player 3 cyan, Player 4 orange.
  - Every player has an engine color: Player 1 blue, Player 2 red, Player 3 green, Player 4 gold.
- **Screen layouts for 3 and 4 players:**
  - **One window:** a 2×2 grid of 16:9 views, or for three players Player 1 on top with Players 2 and 3 below.
  - **Three or four windows,** one per player: for several monitors.
  - **Two windows:** two players side by side in each window.
- **Enemy health option** (Normal, 2x, 3x, 4x). Enemies and bosses take more hits. Health bars look the same, and
  boss phases, scripted events and mission goals work as before. **Normal is exactly the original game.** Obstacles,
  item containers and scenery (meteors, boulders, mines, barriers, oysters, supply crates) are not made tougher.
- **Independent Flight Controls (experimental, off by default).** In the Co-op menu. On rails in an Arwing, boosting
  moves only you ahead and braking lets only you fall behind, within limits, and you glide back into formation
  afterwards. The level itself (enemies, scripted events, radio, bosses) still follows the team, so nobody misses an
  encounter or sets one off early. Takes effect right away, no restart needed.
- **Scenery draw distance** slider (Graphics menu, 100% to 400%). Buildings, trees, rocks and other scenery
  appear further ahead in on-rails levels, so they come into view in the distance instead of popping in. 100% is the
  original game. Enemies still appear exactly when they always do. Raising it works in the pause menu too.
- **Fade in scenery** option (Graphics menu). New scenery, and Meteo's asteroids, fade in over a moment instead of
  popping in. It uses
  a fine dither pattern (a "screen door"), not see-through blending, so nothing ever shows through anything else.
  Enemies and other objects are not faded. Direct3D 11 only.

### Changed

- **Double-tap the screen to change the player count.** Double-tap (or double-click) the game picture to cycle 1, 2, 3 and 4 players; a note shows the new count, which starts with the next level. Handy on a touch screen or handheld. Can be turned off under Co-op > "Double-tap for player count".
- **One death restarts the team.** When any player is shot down, the whole group goes back to the last checkpoint (or the start of the level if nobody reached one), with the checkpoint's score and state. No more free full-health revives for players 2-4, and no points earned twice. The team shares one life counter (1-UPs add to it); at zero it's game over. Single player is unchanged.
- **Great Fox repairs are per player.** Only the player being repaired sees the repair sequence and gets fixed; everyone else keeps playing.
- **One "Recommended look" button** for post effects: bloom, smoothing, sharpening, gentle colour grading, ambient occlusion (HBAO) and tuned lights from shots, bombs, explosions and engines. The old "Default look" button is gone.
- **Faster post effects.** Ambient occlusion is now worked out at half resolution (about four times cheaper, and it looks almost the same). "Full-resolution AO" in the menu brings back the old way. Sun contact shadows were removed. In a 4-player, two-window 4K test, post effects dropped from 3-7 ms to 1-2.6 ms per frame.
- **Ring lights orbit the ring's rim**, following its position and tilt.
- **Gunfire and blasts light up the ground**, such as Corneria's grass, even though the ground has no depth for the lights to read.
- **Lights keep their colour when bright**: a strong light no longer washes out to white, so each shot's light matches the shot's colour.
- **Light brightness (all)** slider: scales every light's brightness at once.
- **Lights brighten textures instead of washing them out**: they scale each surface's own colour (dark parts stay dark), easing off towards 3x as bright.
- **Reflections in the water are lit** by the shots and blasts lighting the real hills and ships above them.
- **Save states**: F5 saves the exact moment, F7 loads it (also in the Co-op menu). Kept until you quit the game.
- **God mode** (Co-op menu, off by default): no player takes damage.
- **Independent Flight Controls in every on-rails level**: the Landmaster (Titania, Macbeth) and the Blue Marine (Aquas) now get it too, not only the Arwing.
- **Light contrast slider** (Post Effects > Lights): how much the lights favour the bright parts of a texture. 1 is the look so far; lower lays the light on evenly, higher keeps dark parts darker.
- Fixed: enemy lasers and other enemy fire only ever hit Player 1. Every player can be hit now (and deflect shots with a barrel roll).
- Fixed: the Aquas boss's red damage flash only showed in Player 1's view.
- **Epic boss explosion light**: a white-hot flash and a shockwave sweeping over the ground, three fireballs circling the blast, cooling to deep red embers that glow on after the fireball is gone. Its colours come from the explosion's own texture, and every part lasts exactly as long as the spheres do.
- Fixed: a boss's big death explosion now lights the ground too (the explosion changes how the ground is drawn, which hid it from the lights).
- Fixed: skipping a level intro with Start could replay the intro (a variable declared with the wrong size in the original code, exposed by the save state memory layout).
- **The game restarts by itself when the player count changes** (3 seconds after the last change, from the menu or by double-tapping; going back to the starting count cancels it). Co-op > "Restart when the player count changes" turns it off.
- **D-pad Right works like C-Right** (answering ROB and teammates) for every player, each on their own controller.
- **No dynamic lights on Aquas** (the other post effects stay on).
- **A performance log for testers:** start the game with the environment variable `STARSHIP_PFX_PROFILE=1` and every 5 seconds the log shows the frame rate, frame times and GPU time per post-effects pass.
- **A somersault no longer stops everyone.** In the original game the whole level follows the ship doing a loop, so in
  co-op one player's somersault held up every other player. Now only the player doing it drifts back a little; the
  others keep flying, shooting and steering, and the looping player glides back into formation. The loop itself, and
  dodging with it, work as before. Single player is unchanged; so are all-range mode, the Landmaster and the Blue
  Marine.
- **Post Effects menu** (DirectX 11). Bloom (strength, falloff, threshold), smoothing (FXAA), sharpening, colour
- Post Effects: new **Ambient occlusion** (strength, radius, and a "Show AO only" view) for soft contact shadows where surfaces meet. Choose **SSAO** or **HBAO** (horizon-based, more accurate in corners).
- Post Effects: **Sun contact shadows** on planets (strength, length), and **Dynamic lights**: lasers, bombs, bomb blasts, enemy shots and explosions light up the ground, walls and ships around them. Each kind has its own colour, brightness and spread, live even while paused. Bombs have their own group with much bigger ranges; the blast light grows with the blast and fades with it. Sprites (trees, poles) no longer shade as solid squares, shots and explosions stay glowing (no AO or shadows on or from them), and sides facing away from the sun can be shaded too. Sun shadows are softer (Shadow softness), longer by default so buildings cast them, and have a Shadow thickness setting for thin walls versus solid buildings. Colour grading, vignette and grain now also apply on the title screen, map and menus (bloom and sharpening stay off there so text stays clean).
- **Every player's lasers have their own colour:** Player 1 green, Player 2 red, Player 3 cyan, Player 4 gold. With the hyper laser they turn purple, for everyone. Dynamic lights from lasers use the same colour, and one shared brightness and spread setting covers every player's lasers.
- Post Effects: dynamic lights **fade in and out** instead of switching off the moment a shot or blast is gone (Fade time setting).
- Post Effects: **booster lights** in each player's engine colour, brighter while boosting and dimmer while braking; **ring lights** that flicker gently, yellow for gold rings and white for silver; the **bomb blast light** goes from light orange to light blue to blue as it fades.
- Post Effects: **Show AO only** shows just the ambient occlusion, without the sun shadows. Highlight protection now works with Colour grading off too, and booster lights are paler so every player's shows on any ground.
- Post Effects: **Boss explosions** have their own light (colour, brightness, spread) that keeps glowing after the fireball and fades out slowly (Boss explosion fade, 4 seconds by default). A **Default look** button sets RionRage's tuned look.
- Post Effects: **Bloom per material**. Clouds, the sky, ship hulls, the Great Fox and other lit surfaces glow less than real light sources (engines, lasers, explosions, the sun), each with its own slider under Bloom. Only the glow changes, not how bright or what colour things are. The HUD, reticles and player names never glow.
- Post Effects no longer touch the reticles, lock-on markers and wingman markers, so they stay crisp and true to colour.
- Post Effects: **Highlight protection** keeps clouds, bright sprites and explosions from blowing out to flat white: their brightest parts roll off smoothly instead of clipping.
  grading (exposure, contrast, saturation, vibrance, temperature, tint, gamma), vignette, film grain and test
  scanlines with an RGB mask. Every effect has its own sliders, all are off by default, and "Recommended look"
  turns on a gentle set. They're drawn on the 3D scene before the HUD, so the HUD never glows; scanlines cover
  the whole picture. Works in every co-op layout and player window.
- **Gold rings belong to whoever flies through them.** Each player has their own count: 3 rings make that player's
  shield gauge bigger, and 6 give the team an extra life. Every player's view shows their own rings and the team
  score next to them. As in the original, being shot down loses the rings picked up in that level.
- **Falco, Slippy and Peppy fly with you again in every co-op mode.** In 0.9.0 the AI Falco sat out co-op missions, so
  his rescue, his lines and the Corneria route that needs him were missing. Now the AI team is there for 2, 3 and 4
  players, as in the original campaign. The cheats that remove teammates still work.
- **Controllers stay with their players.** If a controller disconnects, the others keep their players, and it gets its
  old player back when it reconnects. Before, unplugging controller 1 moved every other controller up one player.
- **Keyboard works in every window.** Keyboard controls for Player 1 now work while any of the game's windows has
  focus, not only the main one.
- **Changing Players or turning co-op off mid-mission** no longer takes controllers away from players still in the
  level. The new setting applies from the next level.

### Fixed

- **Ambient occlusion no longer cuts off meshes at the ground** (Corneria's canyon walls, buildings and trees could look like they were sinking into it). The ground no longer writes depth when AO is on, exactly as in the original game, so AO can't change what's drawn. The ground itself isn't shaded by AO; buildings, walls and ships still are.
- **Back on the world map after leaving a level** (pause > Retry in co-op), the whole Lylat system is in view again; the camera was turning round the planet just left, so part of the map was off screen.
- **Player 1's booster light** never showed (in single player too): a co-op "hidden" flag meant only for players 2-4 was also being checked for player 1.
- **Bombs in co-op:** all players can bomb at the same time; one player's bomb no longer cancels another's.
- **Aquas reticles:** every player gets their own reticle and lock-on.
- **All-Range Mode:** names, markers and reticles no longer flicker or show up in the wrong view with 2-4 players.
- **Flashes and fades are per view:** a player being hit flashes only their own view; level-wide fades and flashes cover every view and both windows.
- **Score counter for players 2-4:** it no longer spins or shows wrong digits, and it resets properly when the level restarts.
- **Aquas in co-op:** each player steers only their own submarine (the subs shared some steering and camera state, so one player's stick moved everyone). Torpedoes also follow the player who fired them.
- **Katina in co-op:** every player can damage the mothership's hatches and core, not just Player 1. The Enemy health setting (2x, 3x, 4x) applies to them as to other bosses.
- **Retry's world map was mostly black.** Only the planet you'd just left was drawn; now the whole Lylat system
  is shown.
- **4-player co-op used versus-mode rules in two places:** players took damage when they flew into each other (they now
  just bump apart, as with 2 or 3 players), and Player 1 being shot down could leave the game stuck instead of
  restarting the mission.
- **Players 3 and 4 had no controls.** Only Player 1's controller slot got buttons automatically, so controllers 3
  and 4 were assigned but did nothing. Players 2 to 4 now get the standard gamepad layout when their slot has never
  been set up (custom layouts are kept).
- **Extra player windows froze after being resized.** A Players 2/3/4 window kept showing its last picture once you
  dragged its edge or maximized it. It now keeps drawing at any size.
- **Radio portrait:** the red flash when a pilot is hit now lines up with the portrait in every layout.
- **Missile alarm:** the warning sound and timer ran once per player view (twice as fast and loud with 2 players, four
  times with 4). They now run once.
- **Help alert:** the "help!" arrow timer ran once per view and pointed with Player 1's camera in every view. It is now
  shown in Player 1's view only, at the right speed.
- **Radar marks:** with 3 or 4 players, the other players' radar marks could take over the AI teammates' marks. Each
  now has its own.
- **Radar marks near the ground:** the versus-mode rule that hides ships flying low no longer hides co-op players.
- **Enemy health:** Falco, Slippy and Peppy took less damage in boss fights (Star Wolf and others) with Enemy health
  above Normal. Friendly pilots are no longer affected.
- **Things moving faster with more players:** some of the original game's drawing code also moves things along. With
  one view per player it ran 2 to 4 times per frame. Fixed:
  - Area 6's boss: arm explosions, damage sounds and radio lines.
  - Smoke from damaged enemies and the Sector X laser explosions (which could also crowd out other effects).
  - Macbeth's hit flashes and a cutscene fade.
  - An Aquas animation.
- **Sound direction:** 3D sounds were placed from the last player's camera (Player 4's with four players). They now
  follow Player 1's view whenever Player 1 can see the source.
- **Performance:** removed a settings lookup that ran for every object on every frame, and the controller check no
  longer rebuilds its device list every frame when nothing has changed.

### For testers

- Automated test mode: `STARSHIP_COOP_AUTOTEST`, `STARSHIP_COOP_BOT`, `STARSHIP_COOP_TEST_SECONDS` and
  `STARSHIP_COOP_SEED`. See `src/port/CoopTest.c`. It does nothing unless those environment variables are set.
  `STARSHIP_COOP_BOT_LOOPS=1` makes the bots somersault often, and `STARSHIP_COOP_TRACE=1` logs each player's spot
  along the track.
- Flight tuning (in `starship.cfg.json`, not in the menu): `gCoopFlightMaxAhead` (700), `gCoopFlightMaxBehind`
  (1100), `gCoopFlightRecoverRate` (0.04), `gCoopFlightRecoverMax` (12), `gCoopFlightLoopLag` (0.2) and
  `gCoopFlightBoostGain` (1.0).

## v0.9.0 Public Beta

First public release: two-player split-screen co-op for the whole campaign, four screen layouts, per-player loadouts and
HUDs, a team score, all-range friendly fire at half damage, installers for Windows and Steam Deck, and automatic updates.
