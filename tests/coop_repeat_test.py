#!/usr/bin/env python3
"""Flies every level twice and checks that both flights are the same, step by step and value by value.

Online co-op depends on this: every PC runs the whole game by itself, and only the players' button presses travel. So
the same presses have to give the same game, whatever graphics card, sound card and settings a PC has. The game's test
pilots fly (src/port/CoopTest.c), src/port/CoopRecord.cpp records everything the game works with after every step, and
this script compares. The second flight gets another renderer, window, picture rate, look and sound on purpose.

  python tests/coop_repeat_test.py                          every level
  python tests/coop_repeat_test.py fortuna katina           only these levels
  python tests/coop_repeat_test.py --players 4 --seed 7     four players who fly in another way
  python tests/coop_repeat_test.py --compare a.rec b.rec    two recordings, such as two PCs' (see --keep)
  python tests/coop_repeat_test.py --net                    two copies of the game that play together over the network

With --net, the two flights are one game together (src/port/net/CoopNet.h): the first copy is the host and flies Player 1,
the second one joins and flies Player 2, and neither knows what the other's pilot does before it gets there. Nobody
else in the network can reach them. --line makes the connection a bad one, and with --players there are three or four copies.

It needs a built game that has its game data already (sf64.o2r), and Python 3.8 or newer. On Windows nothing shows or
sounds, and other work on the PC can go on. On Linux the game's windows do show; "xvfb-run -a python3 tests/..." keeps
them off the screen. The result is 0 if all flights are the same, 1 if any differ, 2 if a flight didn't work.
"""
import argparse
import concurrent.futures
import ctypes
import json
import mmap
import ntpath
import os
import random
import re
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WINDOWS = os.name == "nt"
STEPS_A_SECOND = 30

# With --net: every pair of copies has a port of its own
PORTS = range(47310, 47399)

def free_port(taken):
    """A port that nobody uses, not even another run of this test at the same time (its copies would join the wrong game)"""
    for port in random.sample(PORTS, len(PORTS)):
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
            try:
                probe.bind(("", port))
            except OSError:
                continue
        if port not in taken:
            return port
    raise SystemExit("No port is free between %d and %d" % (PORTS[0], PORTS[-1]))


# The names CoopTest.c knows. "+2" starts in the level's second part, which the pilots don't get to by themselves
LEVELS = ["corneria", "meteo", "meteo+2", "sectorx", "sectorx+2", "sectory", "fortuna", "katina", "aquas", "zoness",
          "solar", "titania", "macbeth", "sectorz", "bolse", "area6", "venom1", "venom2", "andross", "andross+2"]

# These are only flown when somebody names them: training, a point match, a battle royal and a time trial
MORE = ["training", "versus", "versus+2", "versus+3"]

# These go by the clock and end by themselves, or never. In the others, the pilots end the level after a while (see
# --minutes)
TIMED = ("fortuna", "katina", "sectorz", *MORE)

TITLE = b"Star Fox 64 co-op flight 1\n"
END = 0xFFFFFFFF
ADDRESS = 0xADD2E55  # stands for an address in an actor's work values
FORMATS = {"f": "<f", "i": "<i", "u": "<I"}  # the kinds of values


class Problem(Exception):
    """Something that keeps the test from working. Differences between flights aren't one."""


# ---- Recordings ------------------------------------------------------------------------------------------------------


class Recording:
    """A recorded flight. CoopRecord.cpp describes the file."""

    def __init__(self, path):
        try:
            with open(path, "rb") as file:
                self.data = mmap.mmap(file.fileno(), 0, access=mmap.ACCESS_READ)
        except (OSError, ValueError) as error:
            raise Problem(f"can't read the recording {path}: {error}") from None
        end = self.data.find(b"\n\n")
        if self.data[: len(TITLE)] != TITLE or end < 0:
            self.data.close()
            raise Problem(f"{path} isn't a recorded flight of this version")
        self.names = self.data[len(TITLE) : end].decode("ascii").split("\n")
        self.start = end + 2
        self.level_left = None  # True or False once all steps are read, None if the recording breaks off

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.data.close()

    def steps(self):
        """What changed in each step, as it is in the file"""
        at, size = self.start, len(self.data)
        while at + 8 <= size:
            count, reason = struct.unpack_from("<II", self.data, at)
            if count == END:
                self.level_left = reason == 1
                return
            end = at + 4 + 6 * count
            if end > size:
                return
            yield self.data[at:end]
            at = end


def changes(step):
    return dict(struct.iter_unpack("<HI", step[4:]))


def show(kind, *values):
    """Both flights' values as text, with as many digits as it takes to tell them apart"""

    def text(value, digits):
        if value == ADDRESS:
            return "an address"
        number = struct.unpack(FORMATS[kind], struct.pack("<I", value))[0]
        return f"{number:.{digits}g}" if kind == "f" else str(number)

    short = [text(value, 6) for value in values]
    return short if len(set(short)) == len(set(values)) else [text(value, 9) for value in values]


def compare(path_a, path_b):
    """Returns how many steps are the same, whether the level was left, and the first differences as (name, a, b).
    A flight that ends before the other one is a difference too."""
    with Recording(path_a) as a, Recording(path_b) as b:
        if a.names != b.names:
            raise Problem("the two flights were recorded by different versions of the game")
        same = 0
        steps_a, steps_b = a.steps(), b.steps()
        while True:
            step_a, step_b = next(steps_a, None), next(steps_b, None)
            if step_a is None or step_b is None or step_a != step_b:
                break
            same += 1
        for step, flight, path in ((step_a, a, path_a), (step_b, b, path_b)):
            if step is None and flight.level_left is None:
                raise Problem(f"{path} breaks off after step {same}")
        if step_a is None and step_b is None:
            return same, a.level_left, []
        if step_a is None or step_b is None:
            goes_on = ("is over", "goes on") if step_a is None else ("goes on", "is over")
            return same, False, [("the flight", *goes_on)]

        now_a, now_b = changes(step_a), changes(step_b)
        numbers = sorted(n for n in now_a.keys() | now_b.keys() if now_a.get(n) != now_b.get(n))
        # What kind of thing an object is, is one of its values (see ObjectId in include/sf64object.h)
        ids = {name[2:-3]: n for n, name in enumerate(a.names) if name.endswith(" id")}
        # Where only one flight's value changed, the other one's is what both had before
        before = dict.fromkeys([*numbers, *ids.values()], 0)
        for _, step in zip(range(same), a.steps()):
            before.update((n, value) for n, value in changes(step).items() if n in before)
        found = []
        for n in numbers:
            value_a, value_b = now_a.get(n, before[n]), now_b.get(n, before[n])
            if value_a != value_b:
                kind, name = a.names[n].split(" ", 1)
                thing, _, value = name.rpartition(" ")
                if thing in ids and value != "id":
                    known = before[ids[thing]] or now_a.get(ids[thing], 0) or now_b.get(ids[thing], 0)
                    name = f"{thing} (id {known}) {value}"
                found.append((name, *show(kind, value_a, value_b)))
        return same, False, found


def compare_all(paths):
    """The first recording with each of the others. Returns the first difference that there is"""
    results = [compare(paths[0], path) for path in paths[1:]]
    return min(results, key=lambda result: (not result[2], result[0]))


def clock(steps):
    seconds = round(steps / STEPS_A_SECOND)
    return f"{seconds // 60}:{seconds % 60:02}"


def describe(same, differences, most=8):
    """The lines that tell where two flights part"""
    lines = [f"DIFFERENT after {same} equal steps, {clock(same)} into the level"]
    width = max(len(name) for name, _, _ in differences[:most])
    lines += [f"    {name:{width}}  first flight: {a}, second: {b}" for name, a, b in differences[:most]]
    if len(differences) > most:
        lines.append(f"    and {len(differences) - most} more values in the same step")
    return lines


# ---- Flights ---------------------------------------------------------------------------------------------------------


def find_game(folder):
    """The game's program and its data, in the given folder or where the build puts them"""
    name = "Starship.exe" if WINDOWS else "Starship"
    places = [folder] if folder else [os.path.join(ROOT, *p.split("/")) for p in (
        "build/x64/Release", "build/x64/Debug", "build-cmake", "build-cmake/Release", "build", "build/Release", ".")]
    for place in places:
        if os.path.isfile(os.path.join(place, name)):
            data = [os.path.join(place, file) for file in ("sf64.o2r", "starship.o2r")]
            for file in data:
                if not os.path.isfile(file):
                    raise Problem(f"{file} is missing: start the game once, so that it takes its data from your ROM")
            return os.path.abspath(os.path.join(place, name)), data
    raise Problem(f"no {name} in {' or '.join(places)}: build the game first, or name its folder with --game")


def shared_settings():
    """The settings that the copies of a game together have to agree on, and those that everybody keeps (the lists in
    CoopNetSettings.h). Stops if the game's code reads one that is in neither list."""
    with open(os.path.join(ROOT, "src", "port", "net", "CoopNetSettings.h"), encoding="utf-8") as file:
        shared, own = file.read().split("constexpr const char* kOwn[]")
    shared, own = (set(re.findall(r'^ *(?:{ )?"([^"]+)"', text, re.M)) for text in (shared, own))
    known = shared | own
    for folder in ("src/engine", "src/overlays", "src/sys", "src/audio", "src/mods", "src/port/mods"):
        for place, _, names in os.walk(os.path.join(ROOT, *folder.split("/"))):
            for name in names:
                if name.endswith((".c", ".inc", ".h")):
                    with open(os.path.join(place, name), encoding="utf-8", errors="replace") as file:
                        text = file.read()
                    read = set(re.findall(r'CVar[GS]et\w+\(\s*"([^"]+)"', text))
                    # (Names that the code puts together: the looks of the 3D picture, and checkpoints, which a game
                    # together doesn't have)
                    others = set(re.findall(r'CVar[GS]et\w+\(\s*([^"\s][^,]*),', text)) - {
                        "sStereoSets[set].strengthVar", "sStereoSets[set].screenVar", "buffer"}
                    if others:
                        raise Problem(f"{name} reads settings whose names can't be checked: {', '.join(sorted(others))}")
                    if read - known:
                        raise Problem(f"{name} reads {', '.join(sorted(read - known))}: put it into one of the lists in "
                                      "src/port/net/CoopNetSettings.h")
    return shared


def settings(second, players):
    """The game's settings. The second flight's are different in everything that may differ between two players' PCs."""
    cvars = {"gCoopSplitscreen": 1, "gCoopPlayers": players, "gCoopCheckUpdates": 0, "gCoopAutoRestart": 0,
             "gVsyncEnabled": 0, "gMatchRefreshRate": 0}
    window = {"AudioBackend": "sdl", "Fullscreen": {"Enabled": False}, "PositionX": 100, "PositionY": 100}
    if second:
        # One smoothed picture for a step, then two, in a very wide window. The radio's voices are off
        cvars.update({"gInterpolationFPS": 45, "gGameMasterVolume": 0.5, "gVoiceVolume": 0.0, "gMainMusicVolume": 0.2})
        window.update({"Width": 800, "Height": 250})
    else:
        # One picture for a step as in the original, with all the effects that the renderer has
        cvars.update({"gInterpolationFPS": 30, "gMSAAValue": 4, "gPostFx": 1, "gPfxBloom": 1, "gPfxLights": 1,
                      "gPfxAO": 1})
        window.update({"Width": 640, "Height": 480})
    if WINDOWS:
        window["Backend"] = {"Id": 1, "Name": "OpenGL"} if second else {"Id": 0, "Name": "DirectX 11"}
    return {"CVars": cvars, "Window": window}


def make_job():
    """Windows: the games in a "job" end as soon as this script ends, even if only its terminal was closed. Nobody would
    notice them flying on without windows."""
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.CreateJobObjectW.restype = ctypes.c_void_p
    job = ctypes.c_void_p(kernel.CreateJobObjectW(None, None))
    limits = ctypes.create_string_buffer(144)  # JOBOBJECT_EXTENDED_LIMIT_INFORMATION, information class 9
    struct.pack_into("<I", limits, 16, 0x2000)  # its LimitFlags: JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE
    kernel.SetInformationJobObject(job, 9, limits, len(limits))
    return lambda process: kernel.AssignProcessToJobObject(job, ctypes.c_void_p(int(process._handle)))


def use_all_cores(process):
    """Windows: lets a flight use the fast cores too. Windows keeps programs that have a low priority and no window on a
    processor's small cores. With other work on those, the flights stood still while the fast cores had little to do."""
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    state = (ctypes.c_uint32 * 3)(1, 1, 0)  # PROCESS_POWER_THROTTLING_STATE: version 1, execution speed: not throttled
    kernel.SetProcessInformation(ctypes.c_void_p(int(process._handle)), 4, state, ctypes.sizeof(state))


class Flights:
    """Runs the game, and stops what is still running when the test is interrupted"""

    def __init__(self, options):
        self.options = options
        self.program, self.data = find_game(options.game)
        self.ports, self.ports_lock = {}, threading.Lock()
        self.running = set()
        self.lock = threading.Lock()
        self.stopped = False
        self.add_to_job = make_job() if WINDOWS else lambda process: None

    def stop(self):
        with self.lock:
            self.stopped = True
            for process in self.running:
                process.kill()

    def start(self, folder, level, number):
        """Starts one flight in a folder of its own. (number: 0 is the first one, all others get other settings)"""
        second = number > 0
        os.makedirs(folder)
        for file in self.data:
            shutil.copy(file, folder)
        chosen = settings(second, self.options.players)
        if self.options.net:
            # The one who joins has other rules, which mustn't count, and doesn't want any flashes, which counts for both. The
            # host has the stick upside down
            chosen["CVars"].update({"gCoopSplitscreen": 0, "gCoopPlayers": 3, "gCoopEnemyHealth": 0, "gLaserRangeMult": 50,
                                    "gRapidFire": 1, "gTeamFaces": 0, "gDisableGorgonFlash": 1} if second else
                                   {"gCoopEnemyHealth": 1, "gInvertYAxis": 1})
        with open(os.path.join(folder, "starship.cfg.json"), "w", encoding="utf-8") as file:
            json.dump(chosen, file, indent=4)

        env = {name: value for name, value in os.environ.items() if not name.startswith("STARSHIP_")}
        more = 6 if self.options.intros else 4  # the end of a level, and its opening scene
        env.update({
            "SHIP_HOME": folder,  # where the game looks for its files on Linux and macOS
            "SDL_AUDIODRIVER": "dummy",
            "SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT": "0x0001/0x0001",  # no real gamepads
            "STARSHIP_COOP_AUTOTEST": level,
            "STARSHIP_COOP_BOT": "1" if self.options.mortal else "god",
            "STARSHIP_COOP_SEED": str(self.options.seed),
            "STARSHIP_COOP_RECORD": "flight.rec",
            "STARSHIP_COOP_RECORD_STEPS": str(round((self.options.minutes + more) * 60 * STEPS_A_SECOND)),
        })
        if self.options.intros:
            env["STARSHIP_COOP_BOT_INTROS"] = "1"
        if level not in TIMED:
            env["STARSHIP_COOP_BOT_FINISH"] = str(round(self.options.minutes * 60))
        if second:
            env["STARSHIP_COOP_RECORD_OTHER_SOUND"] = "1"
        if self.options.net:
            with self.ports_lock:  # (the levels start side by side)
                if level not in self.ports:
                    self.ports[level] = free_port(self.ports.values())
                port = self.ports[level]
            env.update({"STARSHIP_NET": "join" if second else "host", "STARSHIP_NET_PORT": str(port),
                        "STARSHIP_NET_COPIES": str(self.options.players)})
            if second:
                env["STARSHIP_NET_TWIST"] = "1"
            if self.options.before == "both":
                env["STARSHIP_NET_LEAVE"] = "900"
            elif self.options.before and second == (self.options.before != "host"):
                env["STARSHIP_NET_BEFORE"] = "solar/12"
            if self.options.line:
                env["STARSHIP_NET_LINE"] = self.options.line
        if self.options.same_math:
            env["STARSHIP_COOP_SAME_MATH"] = "1"
        if not self.options.real_time:
            env["STARSHIP_COOP_FAST"] = "1"

        extra = {}
        if WINDOWS:
            extra["creationflags"] = subprocess.BELOW_NORMAL_PRIORITY_CLASS
            if not self.options.show:
                extra["startupinfo"] = subprocess.STARTUPINFO(
                    dwFlags=subprocess.STARTF_USESHOWWINDOW, wShowWindow=subprocess.SW_HIDE)
        with self.lock, open(os.path.join(folder, "output.txt"), "wb") as output:
            if self.stopped:
                raise Problem("interrupted")
            process = subprocess.Popen([self.program, "--novr"], cwd=folder, env=env, stdin=subprocess.DEVNULL,
                                       stdout=output, stderr=output, **extra)
            self.add_to_job(process)
            if WINDOWS:
                use_all_cores(process)
            self.running.add(process)
        return process

    def wait(self, process, folder):
        """Waits until a flight is over, and returns its recording"""
        path = os.path.join(folder, "flight.rec")
        size, idle = -1, 0
        try:
            while process.poll() is None:
                time.sleep(0.1)
                now = os.path.getsize(path) if os.path.exists(path) else 0
                size, idle = now, (idle + 1 if now == size else 0)
                # 5 minutes: the flights only get what other programs leave them. Counted, not timed: the PC may have
                # been asleep
                if idle == 5 * 600:
                    raise Problem("nothing recorded for 5 minutes: the game hangs, or the PC is too busy" +
                                  self.last_words(folder))
        finally:
            process.kill()
            process.wait()
            with self.lock:
                self.running.discard(process)
        if self.stopped:
            raise Problem("interrupted")
        if process.returncode == 4:
            raise Problem("the game crashed" + self.crash_report(folder))
        if process.returncode != 0:
            raise Problem(f"the game ended with code {process.returncode}" + self.last_words(folder))
        if not os.path.exists(path):
            raise Problem("the game recorded nothing: is it built with src/port/CoopRecord.cpp?")
        return path

    @staticmethod
    def last_words(folder):
        text = []
        for name in ("output.txt", "cooptest.log"):
            path = os.path.join(folder, name)
            if os.path.exists(path):
                with open(path, encoding="utf-8", errors="replace") as file:
                    text += [line.strip() for line in file if line.strip()][-3:]
        return "".join("\n    " + line[:200] for line in text)

    @staticmethod
    def crash_report(folder):
        """What CoopRecord.cpp left in the log: the places in the code (Windows), otherwise the places in the programs,
        such as a graphics driver, or all lines but the registers"""
        with open(os.path.join(folder, "cooptest.log"), encoding="utf-8", errors="replace") as file:
            report = file.read().rpartition("crash: ")[2]
        calls = re.findall(r"(\S+) in (\S[^\n]*?)Line: (\d+)", report)
        lines = [f"{name} ({ntpath.basename(path)}:{line})" for name, path, line in calls]
        if not lines:
            places = re.findall(r"^Offset: (\S+)\s+In: ([^\r\n]+)", report, re.M)
            lines = [f"{ntpath.basename(path)}+{offset}" for offset, path in places]
        if not lines:
            lines = [line for line in report.splitlines() if not re.match(r"(\w{2,3}|EFLAGS): +0x", line)]
        return "".join("\n    " + line[:200] for line in lines[:8])

    def fly_twice(self, level, folder):
        """Flies a level twice, both flights at the same time, and compares them. (Or as often as there are players, if
        they play together)"""
        names = ("first", "second", "third", "fourth")[: self.options.players if self.options.net else 2]
        folders = [os.path.join(folder, level, name) for name in names]
        processes = []
        try:
            for number, each in enumerate(folders):
                processes.append(self.start(each, level, number))
            paths = [self.wait(process, each) for process, each in zip(processes, folders)]
            result = compare_all(paths)
            if self.options.keep:
                for path, name in zip(paths, names):
                    shutil.move(path, os.path.join(self.options.keep, f"{level}-{name}.rec"))
            return result
        finally:
            for process in processes:
                if process.poll() is None:
                    process.kill()
                    process.wait()
            shutil.rmtree(os.path.join(folder, level), ignore_errors=True)


def run(options):
    flights = Flights(options)
    levels = options.levels or LEVELS
    for level in levels:
        if level not in LEVELS + MORE:
            raise Problem(f"there is no level {level}. The levels: {' '.join(LEVELS + MORE)}")
    options.jobs = min(options.jobs, len(levels))
    if options.net:
        shared_settings()
    if options.keep:
        os.makedirs(options.keep, exist_ok=True)
    if not WINDOWS and hasattr(os, "nice"):
        os.nice(5)

    print(f"Flying {len(levels)} level{'s' if len(levels) > 1 else ''} "
          f"{f'in {options.players} connected copies' if options.net else 'twice'} with {options.players} players, "
          f"{options.minutes:g} minutes and then to the end, {options.jobs} at a time:\n{flights.program}", flush=True)
    began = time.monotonic()
    different, failed = [], []
    folder = tempfile.mkdtemp(prefix="coop-repeat-")
    pool = concurrent.futures.ThreadPoolExecutor(options.jobs)
    try:
        tasks = {pool.submit(flights.fly_twice, level, folder): level for level in levels}
        for task in concurrent.futures.as_completed(tasks):
            level = tasks[task]
            try:
                same, level_left, differences = task.result()
            except Problem as problem:
                failed.append(level)
                print(f"{level:10} DIDN'T WORK: {problem}", flush=True)
                continue
            if differences:
                different.append(level)
                print(f"{level:10} " + "\n".join(describe(same, differences)), flush=True)
            else:
                print(f"{level:10} the same, all {same} steps ({clock(same)}, "
                      f"{'to the end of the level' if level_left else 'the level went on'})", flush=True)
    finally:
        flights.stop()
        pool.shutdown(wait=True)
        shutil.rmtree(folder, ignore_errors=True)

    took = clock((time.monotonic() - began) * STEPS_A_SECOND)
    print(f"{len(levels) - len(different) - len(failed)} of {len(levels)} the same, in {took} minutes.", end="")
    print(f" Different: {', '.join(sorted(different))}." if different else "", end="")
    print(f" Didn't work: {', '.join(sorted(failed))}." if failed else "")
    return 2 if failed else 1 if different else 0


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("levels", nargs="*", metavar="level", help=f"one or more of: {' '.join(LEVELS)} (default: all of these), "
                        f"{' '.join(MORE)}")
    parser.add_argument("--compare", nargs=2, metavar="FILE", help="compare two recordings, fly nothing")
    parser.add_argument("--game", metavar="FOLDER", help="where the built game and its data are")
    parser.add_argument("--players", type=int, choices=(2, 3, 4), default=2, help="how many fly (default: 2)")
    parser.add_argument("--minutes", type=float, default=5.5,
                        help="how long the pilots fly before they end a level (default: %(default)s)")
    parser.add_argument("--seed", type=int, default=12345, help="another number: the pilots fly in another way")
    parser.add_argument("--mortal", action="store_true", help="the pilots can be shot down (default: they can't)")
    parser.add_argument("--intros", action="store_true",
                        help="the pilots watch each level's opening scene to its end (default: they skip it)")
    parser.add_argument("--jobs", type=int, default=max(1, min(8, (os.cpu_count() or 2) // 5)),
                        help="levels at the same time, two flights each (default here: %(default)s)")
    parser.add_argument("--net", action="store_true", help="copies of the game that play together over the network: two, or as "
                        "many as --players says")
    parser.add_argument("--line", metavar="MS/MS/%", help="with --net: a bad connection, such as 20/30/5: a message takes "
                        "20 to 50 ms, and 5 of 100 get lost")
    parser.add_argument("--before", choices=("host", "guest", "both"),
                        help="with --net: this one has played something else before the game together. (both: together, until "
                        "one of them left)")
    parser.add_argument("--same-math", action="store_true",
                        help="calculate as in a game together, for recordings that are compared with another system's")
    parser.add_argument("--real-time", action="store_true", help="fly at the normal speed, not as fast as the PC can")
    parser.add_argument("--show", action="store_true", help="show the windows on Windows too")
    parser.add_argument("--keep", metavar="FOLDER", help="keep the recordings there (about 5 MB a minute)")
    options = parser.parse_args()
    if options.before and options.players != 2:
        parser.error("--before is for two players")
    try:
        if options.compare:
            same, _, differences = compare(*options.compare)
            print("\n".join(describe(same, differences)) if differences else f"The same, all {same} steps")
            return 1 if differences else 0
        return run(options)
    except Problem as problem:
        print(problem, file=sys.stderr)
        return 2
    except KeyboardInterrupt:
        print("Interrupted", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
