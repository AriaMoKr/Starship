#!/usr/bin/env python3
"""Flies every level on a Quest headset, with nobody in it, and shows how smoothly each one runs.

The game's test pilots fly (src/port/CoopTest.c), in VR and at normal speed. A small script on the headset starts one
level after another, writes down the headset's own statistics and takes pictures. Once it has started it needs neither
the cable nor this PC, so the headset can hang on its charger. All levels take between one and a half and two hours.

  python tests/quest_level_test.py start                    every level
  python tests/quest_level_test.py start katina sectory     only these
  python tests/quest_level_test.py status                   how far it is
  python tests/quest_level_test.py stop                     stops it
  python tests/quest_level_test.py fetch <folder>           when it's over: brings everything here and evaluates it
  python tests/quest_level_test.py report <folder>          evaluates it once more

The headset has to lie inside its play area: outside, it draws its view of the room over the game, and that takes time
from every picture. It also needs some light: in the dark it can't find its position, and covers the game with a message
about that. (But keep sunlight away from its lenses.) For the test it takes itself for worn and stays awake;
that ends with the test, also if it's stopped or breaks off. The player's save and settings aren't touched: a test
flight has a folder of its own. Whoever wants the headset back sooner puts it on and quits the game in the headset's own
menu (the Meta button): that ends the whole test. So does opening the game to play, and it stays open then.

It needs the app with its game data on the headset (android/README.md), the headset in developer mode on a USB cable,
adb (--adb, or ADB in the environment, or on the PATH), and Python 3.8 or newer.
"""
import argparse
import bisect
import json
import math
import os
import re
import shutil
import statistics
import subprocess
import sys
import tempfile
import time

APP = "io.github.ariamokr.starship"
FILES = f"/sdcard/Android/data/{APP}/files"
DEVICE = "/data/local/tmp/starship-test"

# The names CoopTest.c knows, those that are likely to be heavy first, in case the test has to end early. "+2" starts in
# the level's second part. Fortuna, Katina and Sector Z go by the clock; the pilots end the others after a while
LEVELS = ["corneria", "katina", "sectory", "area6", "bolse", "fortuna", "sectorz", "venom2", "andross", "andross+2",
          "macbeth", "solar", "zoness", "titania", "aquas", "venom1", "meteo", "meteo+2", "sectorx", "sectorx+2"]
TIMED = ("fortuna", "katina", "sectorz")
MORE = ("ending", "training")  # by name only

ROOM = ("It draws its view of the room over the game, so it lies outside its play area. Lay it down inside: that view "
        "takes time from every picture.")
COVERED = ("The headset shows something else in front of the game{}, so nothing can be measured. In a dark room it "
           "can't find its position: turn on a light. Any other message has to be answered, with the headset on. Then "
           "stop this test (stop --discard) and start it again.")

ON_THE_HEADSET = r"""#!/system/bin/sh
# Flies the levels in plan.txt, one after another. tests/quest_level_test.py has put this here and started it.
cd "$(dirname "$0")" || exit 1
APP=@APP@
FILES=@FILES@
PICTURES=@PICTURES@
LOG=
TAGS="VrApi:I StarshipVR:V Starship:V SDL:V SDL/APP:V AndroidRuntime:E DEBUG:V libc:F"
TAGS="$TAGS ActivityManager:I ActivityTaskManager:I"
FIRST=1
FAILED=0
FLIGHT= # the flight's process ("?": started, but not seen yet)
echo $$ > pid

say() { echo "$(date +%s) $*" >> progress.txt; }
power() { am broadcast -a "com.oculus.vrpowermanager.$1" > /dev/null 2>&1; }

# As if worn, and awake: otherwise a headset that nobody moves goes to sleep after some minutes
awake() {
    power prox_close
    power wake
}

# Closes the flight, but not the game in another process: that one was started by somebody who wants to play
close() {
    pid=$(pidof $APP)
    [ -n "$pid" ] && { [ "$pid" = "$FLIGHT" ] || [ "$FLIGHT" = "?" ]; } && am force-stop $APP
}

# However it ends, the headset is as it was before
finish() {
    trap '' HUP INT TERM EXIT
    [ -n "$LOG" ] && kill "$LOG"
    close
    rm -rf $FILES/test-flight.txt $FILES/test
    for i in 1 2 3 4 5 6 7 8 9 10; do # (as often as it was asked to stay awake)
        power release_wake
        dumpsys vrpowermanager | grep -q "^MountWakeLock count: 0" && break
    done
    power automation_disable
    (cd $FILES && sha1sum default.sav starship.cfg.json) > saves-after.txt 2> /dev/null
    say "end $1"
    rm -f pid
    exit 0
}
trap 'finish "it was interrupted"' HUP INT TERM EXIT

# Have the pilots written such a line, since then? In their own log, or in Android's if that one can't be read
wrote() {
    grep -q "^$1" $FILES/test/cooptest.log 2> /dev/null ||
        logcat -d -T "$2.000" StarshipVR:I '*:S' | grep -q "\[cooptest\] $1"
}

# Were there too few pictures in the last second?
slow() {
    logcat -d -t 300 --pid="$1" VrApi:I '*:S' | grep "FPS=" | tail -n 1 |
        sed 's/.*FPS=\([0-9]*\)\/\([0-9]*\).*/\1 \2/' | { read -r fps hz && [ "$fps" -lt $((hz - 4)) ]; }
}

fly() { # name, how many seconds it may take
    pid=$(pidof $APP)
    [ -n "$pid" ] && [ "$pid" != "$FLIGHT" ] && finish "somebody plays"
    mkdir -p "$1"
    rm -rf $FILES/test
    # Made here, so that they can be removed here, and open for the app. (Not with "chmod 777": that would take away
    # what gives the files in this folder to a group that this script belongs to, and it couldn't read what the app
    # writes)
    mkdir -p $FILES/test/logs $FILES/test/mods
    cp settings.json $FILES/test/starship.cfg.json
    cp "$1.txt" $FILES/test-flight.txt
    chmod -R a+rwX $FILES/test
    chmod a+rw $FILES/test-flight.txt
    logcat -v epoch -T 1 -f "$1/headset.log" $TAGS '*:S' &
    LOG=$!
    echo $LOG > log.pid
    say "start $1"
    FLIGHT="?"
    am start -n $APP/.StarshipActivity > /dev/null 2>&1

    began=$(date +%s)
    launched=$began
    front=$began
    picture=0
    over=0
    n=0
    pid=
    flying=
    end=
    while [ -z "$end" ]; do
        sleep 2
        n=$((n + 1))
        now=$(date +%s)
        # (the last moments of this flight; the one before has written the same lines)
        since=$((now - 20))
        [ $since -lt $launched ] && since=$launched
        pid=$(pidof $APP)
        [ "$FLIGHT" = "?" ] && [ -n "$pid" ] && FLIGHT=$pid
        # (another number: this flight is over, and somebody has already started the game again)
        [ "$pid" != "$FLIGHT" ] && pid=
        if [ -e stop ]; then
            end="stopped"
        elif [ -z "$pid" ] && [ "$FLIGHT" != "?" ]; then
            if wrote "DONE" $since; then
                end="done"
            # (a game that crashes or is stopped from outside doesn't get this far)
            elif logcat -d -T "$since.000" SDL:V '*:S' | grep -q "Finished main function"; then
                end="quit in the headset"
            else
                end="gone"
            fi
        elif [ -z "$flying" ]; then
            if wrote "event .*gamestate 7 " $launched; then
                flying=1
                began=$now
                front=$now
                picture=$((now - 20)) # (the first one after ten seconds: it would disturb the start)
                say "flying $1"
            elif [ -n "$pid" ] && [ $((now - began)) -ge 20 ] && [ -e $FILES/test-flight.txt ]; then
                end="this app has no test flights"
            # (the first one may have to wait until somebody has answered the headset's question about the boundary)
            elif [ $((now - began)) -ge $((FIRST ? 600 : 120)) ]; then
                end="didn't start"
            fi
        elif [ $((now - began)) -ge "$2" ]; then
            end="didn't end"
        else
            [ $over = 0 ] && wrote "DONE" $since && over=$now
            if [ $over != 0 ]; then
                [ $((now - over)) -ge 30 ] && end="didn't quit"
            elif [ $PICTURES = 1 ] &&
                { [ $((now - picture)) -ge 30 ] || { [ $((now - picture)) -ge 15 ] && slow "$pid"; }; }; then
                picture=$now
                screencap -p "$1/$now.png" 2> /dev/null
            fi
        fi
        if [ $((n % 15)) = 0 ] && [ -z "$end" ]; then
            if ! dumpsys power | grep -q "mWakefulness=Awake"; then
                say "asleep, waking it"
                input keyevent KEYCODE_WAKEUP
                awake
            fi
            dumpsys activity activities | grep -m 1 topResumedActivity | grep -q "$APP/" && front=$now
            [ -n "$flying" ] && [ $((now - front)) -ge 120 ] && end="something else is in front"
        fi
        if [ $((n % 30)) = 1 ]; then
            battery=$(dumpsys battery | sed -n 's/^ *level: *//p')
            heat=$(dumpsys battery | sed -n 's/^ *temperature: *//p')
            say "battery $battery% $((heat / 10)) degrees"
            [ "$battery" -le 20 ] && end="the battery is low"
            [ "$heat" -ge 480 ] && end="the headset is hot"
        fi
    done

    close
    sleep 1
    # (the other log is written in blocks: its last lines are missing)
    logcat -v epoch -d -T "$since.000" $TAGS '*:S' > "$1/last.log"
    kill $LOG
    LOG=
    cp $FILES/test/cooptest.log $FILES/test/logs/Starship.log "$1/" 2> /dev/null
    say "over $1 $end"
    FIRST=0
    case $end in
        "didn't start")
            FAILED=$((FAILED + 1))
            [ $FAILED = 2 ] && finish "the app doesn't start any more"
            ;;
        done | gone | "didn't "*) FAILED=0 ;;
        *) finish "$end" ;;
    esac
}

say "begin"
input keyevent KEYCODE_WAKEUP
awake
say "state" $(dumpsys vrpowermanager | grep -E "^(Virtual proximity|MountWakeLock|State)")
while read -r name seconds; do
    # (fly's commands mustn't read the plan)
    fly "$name" "$seconds" < /dev/null
    sleep 3
done < plan.txt
finish "all flown"
"""


class Problem(Exception):
    """Something that keeps the test from working"""


# ---- The headset -----------------------------------------------------------------------------------------------------


class Headset:
    def __init__(self, options):
        which = ["-s", options.serial] if options.serial else ["-d"]
        self.adb = [options.adb or os.environ.get("ADB") or "adb", *which]

    def run(self, *arguments, seconds=60):
        extra = {"creationflags": subprocess.CREATE_NO_WINDOW} if os.name == "nt" else {}
        try:
            done = subprocess.run([*self.adb, *arguments], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                                  stderr=subprocess.PIPE, timeout=seconds, **extra)
        except FileNotFoundError:
            raise Problem(f"no {self.adb[0]}: name it with --adb, or in the environment as ADB") from None
        except subprocess.TimeoutExpired:
            raise Problem("the headset doesn't answer") from None
        # (kept apart: adb also tells there that it starts its server, and that's no answer of the headset's)
        errors = done.stderr.decode("utf-8", "replace").replace("\r", "").strip()
        if done.returncode != 0 and re.search(r"^(adb: |error: )", errors, re.M):
            raise Problem(errors.splitlines()[-1])
        return done.stdout.decode("utf-8", "replace").replace("\r", "").strip()

    def shell(self, command, seconds=60):
        return self.run("shell", command, seconds=seconds)

    def is_testing(self):
        # (by its command line, in case the headset was restarted and something else has the number now)
        answer = self.shell(f"if [ -e {DEVICE}/pid ] && grep -q {DEVICE} /proc/$(cat {DEVICE}/pid)/cmdline "
                            "2>/dev/null; then echo yes; else echo no; fi")
        if answer not in ("yes", "no"):
            raise Problem(f"can't tell whether a test is running: {answer or 'no answer'}")
        return answer == "yes"

    def progress(self):
        """[(when, words)], by the headset's clock"""
        lines = self.shell(f"cat {DEVICE}/progress.txt 2>/dev/null").splitlines()
        return [(int(line.split()[0]), line.split()[1:]) for line in lines if re.match(r"\d+ \w", line)]

    def is_normal(self):
        """Whether the headset goes by its own wear sensor again, and may fall asleep"""
        state = self.shell("dumpsys vrpowermanager | head -20")
        by_sensor = "Virtual proximity state: DISABLED" in state
        return by_sensor and re.search(r"^MountWakeLock count: 0$", state, re.M) is not None

    def shows_room(self):
        """Whether the headset draws its view of the room over the game"""
        lines = self.shell(f"logcat -d -t 400 --pid=$(pidof {APP}) VrApi:I '*:S'").splitlines()
        lines = [line for line in lines if "FPS=" in line]
        return bool(lines) and Flight.values(lines[-1])["room"]

    def covered(self):
        """A text for the user if the headset shows something else than the game, or a message over it"""
        lines = self.shell("dumpsys activity activities | grep topResumedActivity").splitlines()
        if any("GuardianDialog" in line for line in lines):
            return COVERED.format(", a message about its position or its boundary")
        return COVERED.format("") if lines and f"{APP}/" not in lines[0] else ""

    def make_normal(self):
        """Puts back what a test that broke off has left behind"""
        # Its log command would go on for ever, and the next start of the game would be a test flight
        self.shell(f"grep -q headset.log /proc/$(cat {DEVICE}/log.pid)/cmdline 2>/dev/null "
                   f"&& kill $(cat {DEVICE}/log.pid)")
        self.shell(f"cd {FILES} && {{ [ -e test ] || [ -e test-flight.txt ]; }} && am force-stop {APP} "
                   "&& rm -rf test test-flight.txt")
        for _ in range(10):
            if self.is_normal():
                break
            for message in ("release_wake", "automation_disable"):
                self.shell(f"am broadcast -a com.oculus.vrpowermanager.{message}")


def switches(level, options):
    """How the pilots fly a level (CoopTest.c lists the switches)"""
    lines = {"AUTOTEST": level, "BOT": "god", "BOT_AIM": 1, "SEED": options.seed, "BOT_INTROS": 1, "TEST_VIEW": 1,
             "TEST_LIGHTS": options.lights, "TEST_TIMES": 1, "TEST_ONE_LEVEL": 1}
    if level == "ending":
        del lines["TEST_ONE_LEVEL"]
        lines["TEST_SECONDS"] = 400  # (its scenes and credits)
    elif level == "training":
        lines["TEST_SECONDS"] = 120
    elif level not in TIMED:
        lines["BOT_FINISH"] = round(options.minutes * 60)
    lines.update(switch.split("=", 1) for switch in options.switch)
    return "".join(f"STARSHIP_COOP_{name}={value}\n" for name, value in lines.items() if value not in (0, "0"))


def start(headset, options):
    for level in options.names:
        if level not in LEVELS + list(MORE):
            raise Problem(f"there is no level {level}. The levels: {' '.join([*LEVELS, *MORE])}")
    if headset.is_testing():
        raise Problem("a test is running already (see status and stop)")
    if headset.shell(f"[ -d {DEVICE} ] && echo yes") == "yes":
        raise Problem("the last test is still on the headset: fetch it first, or throw it away with stop --discard")
    if not headset.shell(f"pm path {APP}").startswith("package:"):
        raise Problem("the app isn't on the headset")
    if headset.shell(f"pidof {APP}"):
        raise Problem("the game is open on the headset: quit it first")
    if headset.shell(f"[ -s {FILES}/sf64.o2r ] && echo yes") != "yes":
        raise Problem("the app has no game data yet (android/README.md)")
    battery = int(re.search(r"^ *level: (\d+)", headset.shell("dumpsys battery"), re.M)[1])
    if battery < 30:
        raise Problem(f"the headset's battery is at {battery}%: charge it first")

    names = options.names or LEVELS
    # (a level that is named twice gets a second folder, to see how much two flights differ)
    levels = {name if names[:i].count(name) == 0 else f"{name}.{names[:i].count(name) + 1}": name
              for i, name in enumerate(names)}
    folder = tempfile.mkdtemp(prefix="quest-level-test-")
    try:
        def write(name, text):
            with open(os.path.join(folder, name), "w", encoding="utf-8", newline="\n") as file:
                file.write(text)

        write("test.sh", ON_THE_HEADSET.replace("@APP@", APP).replace("@FILES@", FILES)
              .replace("@PICTURES@", str(int(options.pictures))))
        # (with the most seconds that each may take: the opening and the end come on top of what the pilots fly)
        write("plan.txt", "".join(f"{level} {round(options.minutes * 60) + 300}\n" for level in levels))
        for level, name in levels.items():
            write(level + ".txt", switches(name, options))
        # The sound is worked out as always, but nobody hears it
        write("settings.json", json.dumps({"CVars": {"gGameMasterVolume": 0.002, "gVR": {"RefreshRate": options.hz}}}))
        headset.shell(f"mkdir -p {DEVICE}")
        headset.run("push", *(os.path.join(folder, name) for name in sorted(os.listdir(folder))), DEVICE + "/")
    finally:
        shutil.rmtree(folder, ignore_errors=True)
    saves = headset.shell(f"cd {FILES} && sha1sum default.sav starship.cfg.json 2>/dev/null")
    headset.shell(f"echo '{saves}' > {DEVICE}/saves.txt")
    headset.shell(f"setsid sh {DEVICE}/test.sh < /dev/null > {DEVICE}/errors.txt 2>&1 &")
    print(f"Starting {len(levels)} level{'s' if len(levels) > 1 else ''} at {options.hz} Hz...", flush=True)

    until = time.monotonic() + options.wait
    while time.monotonic() < until:
        time.sleep(3)
        lines = headset.progress()
        if any(words[0] == "flying" for _, words in lines):
            time.sleep(6)
            covered = headset.covered()
            if covered:
                print(covered)
                return 1
            print("It flies. The headset can lie down now, and does the rest by itself.")
            if headset.shows_room():
                print(ROOM)
            return 0
        # (if only a level is over, it goes on with the next one)
        if lines and lines[-1][1][0] == "end":
            raise Problem("it ended at once: " + " ".join(lines[-1][1]))
    print("The first level hasn't started yet. If the headset shows a question, about its boundary for example, "
          "somebody has to answer it. It waits for ten minutes (see status).")
    return 0


def status(headset, _):
    lines = headset.progress()
    if not lines:
        print("No test on the headset.")
        return 0
    plan = headset.shell(f"cat {DEVICE}/plan.txt").split()[::2]
    now = int(headset.shell("date +%s"))
    over = [words for _, words in lines if words[0] == "over"]
    battery = [words for _, words in lines if words[0] == "battery"]
    for when, words in lines:
        if words[0] in ("over", "end", "asleep,"):
            print(time.strftime("%H:%M:%S", time.localtime(when)), " ".join(words))
    running = headset.is_testing()
    level = [words[1] for _, words in lines if words[0] == "start"][-1:]
    print(f"{len(over)} of {len(plan)} levels in {(now - lines[0][0]) // 60} minutes, "
          + (f"now {''.join(level)}" if running else "it is over") + (f"; {' '.join(battery[-1])}" if battery else ""))
    covered = headset.covered() if running and any(words[0] == "flying" for _, words in lines[-6:]) else ""
    if covered:
        print(covered)
    elif running and headset.shows_room():
        print(ROOM)
    if not running and lines[-1][1][0] != "end":
        print("It broke off, without putting the headset back: do that with stop.")
    return 0


def stop(headset, options):
    if headset.is_testing():
        headset.shell(f"touch {DEVICE}/stop")
        for _ in range(20):
            time.sleep(1)
            if not headset.is_testing():
                break
        else:
            headset.shell(f"kill $(cat {DEVICE}/pid)")
            time.sleep(3)
    headset.make_normal()
    if options.discard:
        headset.shell(f"rm -rf {DEVICE}")
    print("Stopped." if headset.is_normal() else "Stopped, but the headset may still take itself for worn: restart it.")
    return 0


def fetch(headset, options):
    if headset.is_testing():
        raise Problem("the test is still running (see status and stop)")
    if headset.shell(f"[ -d {DEVICE} ] && echo yes") != "yes":
        raise Problem("no test on the headset")
    folder = options.names[0]
    os.makedirs(folder, exist_ok=True)
    headset.run("pull", DEVICE + "/.", folder, seconds=1200)
    missing = [name for name in headset.shell(f"cd {DEVICE} && find . -type f").splitlines()
               if not os.path.isfile(os.path.join(folder, name))]
    if missing:
        raise Problem(f"{len(missing)} files didn't arrive, such as {missing[0]}: they are still on the headset")
    # (as they were at the end of the test: since then, somebody may have played)
    after = headset.shell(f"cat {DEVICE}/saves-after.txt 2>/dev/null || "
                          f"(cd {FILES} && sha1sum default.sav starship.cfg.json 2>/dev/null)").split()
    with open(os.path.join(folder, "saves.txt"), encoding="utf-8") as file:
        before = file.read().split()
    print("The player's save and settings are " + ("as before." if before == after else "NOT as before the test."))
    headset.make_normal()
    print("The headset goes by its wear sensor again." if headset.is_normal() else
          "The headset may still take itself for worn: restart it.")
    headset.shell(f"rm -rf {DEVICE}")
    return report(None, options)


# ---- The evaluation --------------------------------------------------------------------------------------------------


class Flight:
    """A level's headset.log: what the headset says about each second, and the pilots' lines"""

    def __init__(self, folder, name, end):
        self.name, self.end = name, end
        self.seconds, self.lines = [], []  # [(when, values)], [(when, text)]
        self.work = []  # [(when, how much of that second the game's main thread worked)]
        path = os.path.join(folder, name)
        self.pictures = sorted(int(file[:-4]) for file in os.listdir(path) if re.fullmatch(r"\d+\.png", file))
        lines, known = [], set()
        for log in ("headset.log", "last.log"):  # (the second one begins before the first one ends)
            with open(os.path.join(path, log), encoding="utf-8", errors="replace") as file:
                for line in file:
                    match = re.match(r"\s*(\d+\.\d+)\s+(\d+)\s+\d+ \w (.+?)\s*: (.*\S)\s*\n", line)
                    if match and line not in known:
                        known.add(line)
                        lines.append((float(match[1]), match[2], match[3], match[4]))
        pids = [pid for _, pid, tag, text in lines if tag == "StarshipVR" and "[cooptest]" in text]
        for when, pid, tag, text in lines:
            if pids and pid == pids[-1]:
                if tag == "VrApi" and "FPS=" in text:
                    self.seconds.append((when, self.values(text)))
                elif tag == "StarshipVR" and "[cooptimes]" in text:
                    self.work.append((when, float(re.search(r"working (\d+)", text)[1]) / 1000))
                elif tag == "StarshipVR":
                    self.lines.append((when, text.replace("[cooptest] ", "")))
        self.crash = next((text for _, _, tag, text in lines if tag == "libc" and "Fatal signal" in text), None)
        starts = [when for when, text in self.lines if re.search(r"gamestate 7 ", text)]
        self.start = starts[0] if starts else None
        overs = [when for when, text in self.lines if text.startswith("DONE")]
        self.stop = overs[0] if overs else (lines[-1][0] if lines else None)

    @staticmethod
    def values(text):
        def number(pattern):
            match = re.search(pattern, text)
            return float(match[1]) if match else 0.0
        return {"fps": number(r"FPS=(\d+)"), "hz": number(r"FPS=\d+/(\d+)"), "late": number(r"Stale=(\d+)"),
                "tears": number(r"Tear=(\d+)"), "whole": number(r"CPU&GPU=([\d.]+)"), "graphics": number(r"App=([\d.]+)ms"),
                "system": number(r"TW=([\d.]+)ms") + number(r"GD=([\d.]+)ms"), "room": number(r"GD=([\d.]+)ms") > 0,
                "chip": number(r"GPU%=([\d.]+)") * 100, "heat": number(r"Temp=([\d.]+)"),
                "clock": number(r",(\d+)/\d+MHz")}

    def measured(self):
        """The level's seconds, as (when, values, lights on?, does it count?). The first three are left out, while
        it loads. Those after a picture was taken don't count, which keeps the headset busy, nor those after the lights
        changed. But a picture less than 30 seconds after another one was taken because it was slow already: then the
        next seconds do count, and so does always the second that caused a picture (it carries the picture's time)"""
        lights = [(when, text == "lights on") for when, text in self.lines if text in ("lights on", "lights off")]
        at = [when for when, _ in lights]
        for when, values in self.seconds:
            if self.start is None or not self.start + 3 <= when <= self.stop:
                continue
            i, k = bisect.bisect(self.pictures, when), bisect.bisect(at, when)
            was_slow = i > 1 and self.pictures[i - 1] - self.pictures[i - 2] < 30
            busy = (i and not was_slow and 1 <= when - self.pictures[i - 1] <= 7) or (k and when - at[k - 1] < 4)
            yield when, values, bool(k and lights[k - 1][1]), not busy

    def main_thread(self):
        """What the game's main thread did in the seconds that count, as [(how much of the second it worked, how many
        million steps of the processor that was for each picture)]"""
        seconds = list(self.measured())
        at, answer = [when for when, *_ in seconds], []
        for when, share in self.work:
            i = bisect.bisect(at, when)
            near = min(seconds[max(0, i - 1):i + 1], key=lambda second: abs(second[0] - when), default=None)
            if near and abs(near[0] - when) <= 1 and near[3] and near[1]["fps"] and near[1]["clock"]:
                answer.append((share, share * near[1]["clock"] / near[1]["fps"]))
        return answer

    def slow_places(self):
        """Seconds with too few pictures, those next to each other as one: [first, last, lowest rate, lights on?, does
        one of them count?]"""
        places = []
        for when, values, lights, counts in self.measured():
            if values["fps"] < values["hz"] - 2:
                if places and when - places[-1][1] <= 3:
                    places[-1][1:3] = when, min(places[-1][2], values["fps"])
                    places[-1][4] |= counts
                else:
                    places.append([when, when, values["fps"], lights, counts])
        return places

    def place(self, when):
        """Where the level was at that time: the pilots' last line before it"""
        text = next((text for at, text in reversed(self.lines) if at <= when and text.startswith("t=")), "")
        path, boss = re.search(r" path=(\d+)", text), re.search(r" boss=(\d+)", text)
        at_boss = ", at the boss" if boss and boss[1] != "0" else ""
        return (f"{path[1]} along the path" if path else "at the start") + at_boss


def middle(values):
    return statistics.median(values) if values else 0.0


def most(values):
    """What only one second in twenty is above"""
    return sorted(values)[math.ceil(0.95 * len(values)) - 1] if values else 0.0


def report(_, options):
    folder = options.names[0]
    with open(os.path.join(folder, "progress.txt"), encoding="utf-8") as file:
        progress = file.read().splitlines()
    ends = [(line.split()[2], " ".join(line.split()[3:])) for line in progress if re.match(r"\d+ over ", line)]
    why = next((line.split(" ", 2)[2] for line in progress if re.match(r"\d+ end ", line)), "it broke off")
    try:
        with open(os.path.join(folder, "settings.json"), encoding="utf-8") as file:
            wanted = json.load(file)["CVars"]["gVR"]["RefreshRate"]
    except (OSError, ValueError, KeyError):
        wanted = None
    out = []
    out.append(f"{'level':11} {'flown':>5} {'pictures a second':>18} {'late':>5}  {'graphics time (ms)':>19}  "
               f"{'start to end (ms)':>21}  {'chip busy':>13}  {'main thread':>19}  how it ended")
    out.append(f"{'':11} {'':>5} {'middle':>9} {'lowest':>8} {'':>5}  {'without':>7} {'with lights':>11}  "
               f"{'without':>9} {'with lights':>11}  {'without  with':>13}  {'busy':>8} {'work':>5} {'MHz':>4}")
    slow, everything, disturbed, all_seconds, other_rate, crashes, gaps = [], [], [], [], [], [], False
    for name, end in ends:
        flight = Flight(folder, name, end)
        if flight.crash:
            crashes.append(f"{name}: {flight.crash} (more in {name}/last.log)")
        seconds = list(flight.measured())
        rows = [(when, values, lights) for when, values, lights, counts in seconds if counts]
        disturbed += [values for _, values, _, counts in seconds if not counts]
        all_seconds += [(values, lights) for _, values, lights, _ in seconds]
        others = [values["hz"] for _, values, _, _ in seconds if wanted and values["hz"] != wanted]
        if others:
            other_rate.append(f"{name:11} {len(others)} of {len(seconds)} seconds at {middle(others):.0f}")
        if end == "done" and flight.start and flight.stop - flight.start > 3:
            # (once a second, while the game draws: if the headset's log broke off, what it did after that is unknown)
            should = flight.stop - flight.start - 3
            if len(seconds) < 0.95 * should - 1:
                end += f" (only {len(seconds)} of {should:.0f} seconds are in the log)"
                gaps = True
        if not rows:
            gaps |= end == "done"
            out.append(f"{name:11} {'':>5} {'nothing measured':>18} {'':>5}  {'':>19}  {'':>21}  {'':>13}  {'':>19}  "
                       f"{end}")
            continue
        everything += rows
        flown = round(flight.stop - flight.start)
        fps = [values["fps"] for _, values, _ in rows]
        cells = []
        for on in (False, True):
            part = [values for _, values, lights in rows if lights == on]
            columns = [[values[key] for values in part] for key in ("graphics", "whole", "chip")]
            times = [f"{middle(column):.1f}/{most(column):.1f}" for column in columns[:2]]
            cells.append([*times, f"{middle(columns[2]):.0f}%"] if part else ["-", "-", "-"])
        busy, work = zip(*flight.main_thread()) if flight.main_thread() else ((), ())
        busy = f"{100 * middle(busy):.0f}/{100 * most(busy):.0f}%" if busy else "-"
        work = f"{middle(work):.1f}" if work else "-"
        clock = middle([values["clock"] for _, values, _ in rows])
        out.append(f"{name:11} {flown // 60:2}:{flown % 60:02} {middle(fps):9.0f} {min(fps):8.0f} "
                   f"{sum(values['late'] for _, values, _ in rows):5.0f}  {cells[0][0]:>7} {cells[1][0]:>11}  "
                   f"{cells[0][1]:>9} {cells[1][1]:>11}  {cells[0][2]:>7} {cells[1][2]:>5}  {busy:>8} "
                   f"{work:>5} {clock:4.0f}  {end}")
        for first, last, lowest, lights, counts in flight.slow_places():
            picture = min((p for p in flight.pictures if first - 2 <= p <= last + 12), default=None)
            into = round(first - flight.start)
            slow.append(f"{name:11} {into // 60}:{into % 60:02}, {last - first + 1:3.0f} s, down to {lowest:.0f} "
                        f"a second, lights {'on' if lights else 'off'}, {flight.place(first)}"
                        + ("" if counts else ", just after a picture or a change of the lights")
                        + (f" ({name}/{picture}.png)" if picture else ""))
    if why != "all flown":
        gaps = True
        out += ["", f"Not all levels were flown. The test ended with: {why}"]
    if everything:
        hz = middle([values["hz"] for _, values, _ in everything])
        full = [values["fps"] >= values["hz"] - 1 for _, values, _ in everything]
        # (what comes after a picture may be slow without it as well: the truth lies between these two)
        full_of_all = full + [values["fps"] >= values["hz"] - 1 for values in disturbed]
        heat = [values["heat"] for _, values, _ in everything]
        system = middle([values["system"] for _, values, _ in everything])
        room = sum(values["room"] for _, values, _ in everything)

        def a_minute(key, which=(False, True)):
            part = [values[key] for values, lights in all_seconds if lights in which]
            return 60 * sum(part) / len(part) if part else 0.0

        both = len({lights for _, lights in all_seconds}) == 2
        out += ["", f"{len(full)} seconds measured, {100 * sum(full) / len(full):.1f}% of them with the full {hz:.0f} "
                    f"pictures. {heat[0]:.0f} to {max(heat):.0f} degrees.",
                *([f"(Of all {len(full_of_all)} seconds, with those just after a picture was taken or the lights "
                   f"changed: {100 * sum(full_of_all) / len(full_of_all):.1f}%.)"] if disturbed else []),
                "In all these seconds, per minute (without / with lights):" if both else "In all these seconds, per minute:",
                *(f"  {what}: {a_minute(key):.1f}" + (f" ({a_minute(key, (False,)):.1f} / {a_minute(key, (True,)):.1f})"
                                                      if both else "")
                  for key, what in (("late", "late pictures (the headset shows the one before once more)"),
                                    ("tears", "screen tears (the headset's own last step on a picture takes too long)"))),
                "Times: the middle one / what only one second in twenty is above.",
                f"Graphics time: what the graphics chip needs for a picture. It has {1000 / hz:.1f} ms, and the "
                f"headset's own drawing takes {system:.1f} of them.",
                "Start to end: from the processor's start on a picture until the graphics chip is done. Both work at",
                "the same time, on different pictures, so this may be longer than a picture lasts.",
                "Main thread: it does nearly all of the game's work, so near 100% busy no time is left. MHz is the",
                "processor's speed, which the headset changes as it likes. So between two flights compare only the",
                "work, in million steps of the processor for each picture, and don't count a few percent. (Older apps",
                "tell neither how busy it is nor its work.)"]
        if room:
            out += ["", f"In {100 * room / len(everything):.0f}% of these seconds the headset drew its view of the "
                        "room over the game: it lay outside its play area.",
                    "That takes time from every picture. With the headset on, it runs better than this."]
        out += ["", "Where it was slower (taking the picture slows it down some more):" if slow else
                "It was nowhere slower."] + slow
    if other_rate:
        out += ["", f"Not everywhere at the {wanted} pictures a second that were asked for. (The app takes the nearest rate "
                    "that the headset offers, and a headset that gets too warm lowers it by itself.)"] + other_rate
    if crashes:
        out += ["", "Crashes:"] + crashes
    text = "\n".join(out)
    print(text)
    with open(os.path.join(folder, "report.txt"), "w", encoding="utf-8") as file:
        file.write(text + "\n")
    return 0 if ends and not gaps and all(end == "done" for _, end in ends) else 1


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("what", choices=("start", "status", "stop", "fetch", "report"))
    parser.add_argument("names", nargs="*", metavar="level or folder")
    parser.add_argument("--hz", type=int, default=72, help="how many pictures a second (default: %(default)s)")
    parser.add_argument("--lights", type=int, default=20, metavar="SECONDS",
                        help="the lights go on and off after so many seconds; 0: never on (default: %(default)s)")
    parser.add_argument("--minutes", type=float, default=5.5,
                        help="how long the pilots fly before they end a level (default: %(default)s)")
    parser.add_argument("--seed", type=int, default=12345, help="another number: the pilots fly in another way")
    parser.add_argument("--wait", type=float, default=60, metavar="SECONDS",
                        help="start: how long to watch until the first level flies (default: %(default)s)")
    parser.add_argument("--switch", action="append", default=[], metavar="NAME=VALUE",
                        help="another of the pilots' switches (src/port/CoopTest.c), such as TEST_OLD_DRAWS=1")
    parser.add_argument("--no-pictures", dest="pictures", action="store_false",
                        help="take none: each one keeps the headset busy for some seconds, which don't count then")
    parser.add_argument("--discard", action="store_true", help="stop: throw away what the test has written so far")
    parser.add_argument("--adb", metavar="PROGRAM", help="where adb is")
    parser.add_argument("--serial", help="which headset, if several are connected")
    options = parser.parse_args()
    if not all(re.fullmatch(r"[A-Z0-9_]+=\S+", switch) for switch in options.switch):
        parser.error("a switch looks like TEST_OLD_DRAWS=1")
    if options.what in ("fetch", "report") and len(options.names) != 1:
        parser.error(f"{options.what} needs a folder")
    headset = None if options.what == "report" else Headset(options)
    try:
        commands = {"start": start, "status": status, "stop": stop, "fetch": fetch, "report": report}
        return commands[options.what](headset, options)
    except (Problem, OSError) as problem:
        print(f"It didn't work: {problem}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
