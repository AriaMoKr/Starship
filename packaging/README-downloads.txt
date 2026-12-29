Starship: Co-op Unleashed, AriaMoKr's fork, v@VERSION@
======================================================

SF64 co-op for PC: VR, split screen and 3D, up to 4 players, on one
PC or each at a device of their own in the home network. An unofficial fork of
RionRage's Co-op Unleashed, which is built on Starship by HarbourMasters.
Project page: https://github.com/AriaMoKr/Starship

You need your own SF64 ROM (US 1.0 or 1.1, .z64). None is included.


WINDOWS
-------
1. Unpack the zip into a folder of its own, for example in Documents or
   Games. (Not in "Program Files": the game keeps its files beside it.)
2. Start Starship.exe. Windows may warn that it doesn't know the program,
   because it isn't signed. Click "More info", then "Run anyway".
3. Choose your ROM when the game asks for it. It then makes sf64.o2r from
   it, which takes less than a minute. That only happens once. (If it asks
   for another ROM after that, answer No: that's only for Japanese or
   European voices.)

VR: get your headset ready first (Meta Quest Link, Virtual Desktop or
SteamVR), then start the game. It goes into VR by itself.


LINUX
-----
1. Unpack the archive and start start.sh in its folder. (If a click only
   shows it as text, right-click it and choose "Run as a program", or type
   ./start.sh in a terminal.)
2. Choose your ROM when the game asks for it. It then makes sf64.o2r from
   it, which takes up to a minute without anything to see. That only
   happens once. (If it asks for another ROM after that, answer No.)
If you can't choose a file, because your system has neither zenity nor
kdialog, copy your ROM into this folder as baserom.z64 and start again.
It needs a system with glibc 2.39 or newer, such as Ubuntu 24.04, Debian
13 or later ones. There is no VR on Linux, and hardly anybody has tried
this version yet.


FIRST STEPS
-----------
Plug in or pair one controller per player. Press F1 for the menu; in the
Co-op menu you set the number of players and the screen layout. Controller
1 is Player 1, and so on. In VR the headset's controllers are Player 1's,
and the first gamepad is Player 2's. To open the menu in the headset, hold
the left stick down for half a second; a click closes it.

Keyboard: WASD steer, X fire, C bomb, Z bank, Space pause. F11: full screen.


PLAYING TOGETHER OVER THE HOME NETWORK
--------------------------------------
Up to four PCs, Android phones or tablets play one game together; one of
the devices can be a Quest 3. Everybody has their own view on the whole
screen. (The apps for Android and the Quest are on the project page.)

1. One player waits: F1 > Co-op > Play over the network > Wait for friends.
   Whoever wears a headset has to be this one. Windows may ask whether the
   game may be reached from your network: allow it for private networks.
2. The others choose "Look for a friend's game" in the same menu and join.
3. The first player presses "Start together".

Everybody needs the same version of the game, and game data from the same
version of the ROM. If nobody finds the game that waits, a firewall is the
usual reason. The project page tells what to do, under "Playing over the
network".


UPDATING
--------
When a newer version is out, the game says so at its start on Windows and
offers to open the download page. (You can turn that off in the Co-op
menu.) On Linux, look at the project page now and then. Unpack the new
version over the old one: your settings (starship.cfg.json), saves
(default.sav) and game data (sf64.o2r) aren't in the download, so they
stay as they are.


GOOD TO KNOW
------------
Never pass on sf64.o2r, or a folder that holds it: it's made from your ROM.
The program is CC0 (LICENSE.txt); the libraries in it have licenses of
their own (THIRD-PARTY-LICENSES.txt).
SF64 is Nintendo's. This project has nothing to do with Nintendo.
