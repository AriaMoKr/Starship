# Tests

## Does every level play out the same twice? `coop_repeat_test.py`

For co-op over the network, every PC runs the whole game by itself, and only the players' button presses travel. That
works if the same presses always give the same game, whatever renderer, window, picture rate, sound card and settings a
PC has. Otherwise the PCs drift apart: one shows an enemy where the other one has none.

This test finds out. The game's own test pilots fly every level twice, and a script compares both flights after every
step (30 a second) and value by value: the random numbers, the players, enemies, bosses, shots, items and scenery, the
score, the radio, about 29,000 values in all. The second flight gets another renderer, window, picture rate, look and
sound on purpose.

```sh
python tests/coop_repeat_test.py                          # every level
python tests/coop_repeat_test.py fortuna katina           # only these
python tests/coop_repeat_test.py --players 4 --seed 7     # four players, who fly in another way
python tests/coop_repeat_test.py --intros                 # with the opening scenes, which the pilots skip otherwise
python tests/coop_repeat_test.py --help                   # everything else
```

It needs Python 3.8 or newer, and a built game that has taken its data from your ROM (`sf64.o2r` next to the program).
Nothing gets installed or changed: each flight has a folder of its own, which is deleted afterwards. The flights run
much faster than real time and several at once, so all levels take minutes, not hours.

- **Windows**: no window shows and nothing sounds, so you can go on working.
- **Linux**: the windows do show there. `xvfb-run -a python3 tests/coop_repeat_test.py` keeps them off the screen, but
  then the processor draws the pictures, which takes a few times as long.

Run it after changing anything that isn't only a picture or a sound, and after merging a new version of Co-op Unleashed
or Starship. A line for each level tells how it went:

```
corneria   the same, all 11236 steps (6:15, to the end of the level)
fortuna    DIFFERENT after 4734 equal steps, 2:38 into the level
    gRadioState       first flight: 4, second: 6
    gRadioStateTimer  first flight: 0, second: 10
```

(Fortuna is the same now. This is what the test says without the fix that made every radio line take the same time.)

### When a level differs

What the test names is the first difference, and so the closest to its cause: a moment later everything is different.
Random numbers that differ (`sRandSeed1` to `3`) mean that one flight drew one more or one less in that step, or that
something wrote over them. `actor 12 (id 200)` is `gActors[12]`, a thing of the kind `ObjectId` 200
(`include/sf64object.h`).

Usual causes are game code that reads something that isn't the same on every PC (the clock, the window, a setting for
the picture, whether a sound still plays), and code that writes outside its own memory.

`--keep <folder>` keeps the recordings, and `--compare <a> <b>` compares any two of them, such as the same flight from
two PCs. What gets recorded is listed in `src/port/CoopRecord.cpp`: add what a change adds to the game's state there.

### Two copies that play together

With `--net` the two flights are one game together ([src/port/net/CoopNet.h](../src/port/net/CoopNet.h)). The first copy
of the game is the host and flies Player 1, the second one joins and flies Player 2, and neither knows what the other's
pilot does before it comes over the network. They only talk to each other: nobody else in your network can reach them.

```sh
python tests/coop_repeat_test.py --net                          # every level
python tests/coop_repeat_test.py --net --players 4 corneria     # four copies, one for each player
python tests/coop_repeat_test.py --net --line 20/30/5 corneria  # a bad connection: 20 to 50 ms, and 5 of 100 messages get lost
python tests/coop_repeat_test.py --net --before host            # the host has played something else before
python tests/coop_repeat_test.py --net --before both            # they have played together before, until one of them left
```

It also checks that every setting the game's code reads is in one of the two lists in
[CoopNetSettings.h](../src/port/net/CoopNetSettings.h): those that have to be the same for everybody, and those that
everybody keeps.

**Different systems:** fly with `--same-math --keep <folder>` on each of them, and compare the recordings with `--compare`.
Windows (Microsoft's compiler) and Linux (GCC and Clang) come out the same.

### What it can't tell

- The pilots fly at random. They see most of a level, but hardly ever beat a boss, so after five and a half minutes the
  test ends the level as if they had (`--minutes` changes that). Fortuna, Katina and Sector Z end by the clock.
- It flies the levels, not the map or the menus. Training and versus matches it flies only when you name them: `training`,
  `versus` (points), `versus+2` (battle royal), `versus+3` (time trial).
- Both flights run on the same PC with the same program. Another processor or another build could still calculate
  differently; `--keep` and `--compare` show whether it does.

GitHub can't run it, because the game's data can't be there.

## Do copies stay in step over a bad connection? `coop_lockstep_test.cpp`

The part that keeps several copies of the game together ([src/port/net/Lockstep.h](../src/port/net/Lockstep.h)), without the
game and without a network. Two to four copies with clocks of their own play over an imitated connection that is slow and
irregular, loses messages, doubles them and mixes them up. In the end everybody must have had the same buttons for every
step, no press may be missing, and nobody may have had to wait longer than necessary. It takes a few seconds:

```sh
g++ -std=c++20 -O2 -o coop_lockstep_test tests/coop_lockstep_test.cpp && ./coop_lockstep_test
```

## Does every compiler draw the random numbers in the same order? `coop_rand_order.py`

Where one line of code asks for several random numbers, the compiler decides which one it takes first, and they don't agree.
The game marks such lines (`RAND_ORDER`, see `include/macros.h`). This script finds the ones without the right mark:

```sh
python tests/coop_rand_order.py
```

## How smoothly does every level run on the headset? `quest_level_test.py`

For the game as an app on the Quest ([android/](../android/README.md)). The test pilots fly every level in VR and at normal
speed, while the headset lies on a desk. A small script on the headset starts one level after another and writes down
the headset's own statistics: how many pictures a second there were, how many came too late or were torn, how long the
processor and the graphics chip took for one, and how busy the game's main thread was.

```sh
python tests/quest_level_test.py start                    # every level: between one and a half and two hours
python tests/quest_level_test.py start katina sectory     # only these
python tests/quest_level_test.py start --hz 90            # at 90 pictures a second instead of 72
python tests/quest_level_test.py status                   # how far it is
python tests/quest_level_test.py stop                     # stops it
python tests/quest_level_test.py fetch ../quest-results   # when it's over: brings everything here and evaluates it
```

It needs the headset in developer mode with the app and its game data on it, a USB cable, and `adb`. Once the first level
flies, the headset needs neither the cable nor the PC, and can hang on its charger. Keep sunlight away from its lenses.
**Lay it down inside its play area.** Outside, it draws its view of the room over the game, and that takes time from every
picture (1 to 2 of 13.9 ms on a Quest 3). `start`, `status` and the evaluation say so if it does. **Leave a light on.**
In the dark the headset can't find its position, and covers the game with a message about that. `start` and `status`
notice this too.

- For the test the headset takes itself for worn and stays awake. That ends with the test, also when it's stopped. If
  `status` says that it broke off, `stop` puts the headset back. `fetch` checks it.
- The player's save and settings aren't touched: a test flight has a folder of its own, which is deleted afterwards.
  `fetch` compares both with how they were before.
- Whoever wants the headset back sooner puts it on and quits the game in the headset's own menu (the Meta button). That
  ends the whole test, and so does opening the game to play: it stays open then. The test also stops when something else
  is in front for two minutes, and when the battery is low or the headset hot.
- The recommended lights go on and off every 20 seconds, so that each level is measured with and without them.
- `--hz` counts for the test flights only, not for the player's settings. A headset that gets too warm lowers a higher
  rate to 72 by itself, and the evaluation says so.
- There is a picture every half minute, and one whenever the headset shows too few pictures a second. They tell what was
  to be seen there. Each one keeps the headset busy for some seconds, which don't count then. `--no-pictures` takes none:
  better for comparing two versions, because the pilots fly the same way each time.

What it can't tell: how the game feels, and whether it plays the same as on a PC.

## Who gets which gamepad? `coop_gamepads_test.cpp`

Unit tests for the assignment of gamepads to players (`src/port/CoopGamepads.h`). They need neither the game nor its
data; the first lines of the file tell how to build and run them.
