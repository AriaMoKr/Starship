#!/usr/bin/env python3
"""Pictures from outside: the player, their room and the miniature in one picture (AR on a Quest, see README.md here).

  outside_pictures.py [folder]
        Waits for pictures. Headset and phone (or tablet) are connected to this PC (adb), with USB debugging allowed
        on both, and the phone stands beside the table with its camera on it. In the headset, under AR, the player
        shows where the camera and the table are, and then takes pictures with a click on the left stick. At the same
        moment this starts the phone's camera. The finished picture is in the folder (by default: outside, where this
        is started).
  outside_pictures.py combine <photo> <picture.png> [more pictures.png ...] [--corners x,y x,y x,y x,y]
        Puts pictures together that are there already. The app's picture needs its .json file beside it. All of them
        have to be from the same place of the camera.

The first time, and whenever the camera has been moved, it asks for the table's four corners in the photo: a window
opens, and they are clicked in the order in which they were shown in the headset. --corners gives them without a
window (in pixels of the photo, as it's seen upright).

With --show each finished picture also appears on the phone's screen, some seconds later. (With its front camera the
screen faces the player.) It's saved there, too, under Pictures/Outside.

Needs Python 3 with numpy and Pillow, and adb (Android's platform-tools). Nothing is installed on the phone: the photo
is taken by its own camera app and stays there. Nothing leaves these devices.
"""
import argparse
import datetime
import json
import math
import os
import queue
import re
import shutil
import subprocess
import sys
import threading
import time

import numpy as np
from PIL import ExifTags, Image, ImageOps

APP = "io.github.ariamokr.starship"
WIDTH = 2560  # of the finished pictures, at most


# ---------------------------------------------------------------------------------------------------------------------
# Which way the camera looks

def turned(vector):
    """The matrix that turns around this axis, by its length (radians)"""
    angle = np.linalg.norm(vector)
    if angle < 1e-12:
        return np.eye(3)
    x, y, z = vector / angle
    k = np.array([[0, -z, y], [z, 0, -x], [-y, x, 0]])
    return np.eye(3) + math.sin(angle) * k + (1 - math.cos(angle)) * k @ k


def looking(place, at):
    """A camera at this place that looks there, upright. The columns: to its right, up, and back"""
    back = np.subtract(place, at)
    back = back / np.linalg.norm(back)
    right = np.cross([0, 1, 0], back)
    right /= np.linalg.norm(right)
    return np.column_stack([right, np.cross(back, right), back])


class Camera:
    """turn: as above. focal: in pixels. size: the photo's"""

    def __init__(self, turn, place, focal, size):
        self.turn, self.place, self.focal, self.size = turn, np.asarray(place, float), focal, size

    def seen(self, points):
        """These points as the camera has them: to its right, up, and back"""
        return (np.asarray(points, float) - self.place) @ self.turn

    def pixels(self, points):
        x, y, z = self.seen(points).T
        return np.column_stack([self.size[0] / 2 - self.focal * x / z, self.size[1] / 2 + self.focal * y / z])


def around(points):
    """The order in which these four points go around their middle"""
    x, y = (points - points.mean(axis=0)).T
    return np.argsort(np.arctan2(y, x)).tolist()


def turn_of(q):
    """The matrix of a quaternion (x, y, z, w)"""
    x, y, z, w = q
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                     [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                     [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])


def find_camera(facts, clicked, focal, size):
    """The camera that sees the table's corners where they were clicked. What is known already, only roughly: its place and
    the corners' (the player touched them with the controller: 1 cm), its focal length (from the photo: 2 %), and where
    the controller's front is, as seen from the point that the headset tracks (2 cm).
    Beside it: how far the corners are off (pixels), how far the camera is from where it was shown (m), and how
    unlikely all that is"""
    shown = np.asarray([facts["camera"]["place"]] + facts["corners"], float)
    turns = np.array([turn_of(at["turn"]) for at in facts["shown"]]) if "shown" in facts else np.zeros((5, 3, 3))
    clicked, corners = np.asarray(clicked, float), shown[1:]
    exact = size[0] * 0.0015  # (how well a corner is clicked)
    middle = (clicked.mean(axis=0) - np.divide(size, 2)) / focal
    start = looking(shown[0], corners.mean(axis=0))
    # Turned so far that the middle of the corners is where it was clicked
    start = start @ turned([0, math.atan(middle[0]), 0]) @ turned([math.atan(middle[1]), 0, 0])

    # x: how far it's turned from there (3), focal length, the front (3), and the errors of the five places (15)
    def guess(x):
        places = shown + turns @ x[4:7] + x[7:].reshape(5, 3)
        return Camera(start @ turned(x[:3]), places[0], focal * math.exp(x[3]), size), places[1:]

    def off(x, order):
        tried, table = guess(x)
        if tried.seen(table)[:, 2].max() > -0.01:
            return np.full(27, 1e6)  # (that camera looks away from the table. In the formula it sees a mirror image)
        beside = (tried.pixels(table) - clicked[order]) / exact
        return np.concatenate([beside.ravel(), [x[3] / 0.02], x[4:7] / 0.02, x[7:] / 0.01])

    best = None
    # The corners may have been shown and clicked in any order. Both go around the table, and the rest is tried
    ring, ring_clicked = around(corners[:, [0, 2]]), around(clicked)
    orders = [[order for _, order in sorted(zip(ring, [ring_clicked[(first + step * i) % 4] for i in range(4)]))]
              for first in range(4) for step in (1, -1)]
    for order in sorted(orders, key=lambda order: order != [0, 1, 2, 3]):
        x, worst = np.zeros(22), 1e-3
        now = off(x, order)
        for _ in range(40):
            slope = np.column_stack([(off(x + step, order) - now) / 1e-6 for step in np.eye(22) * 1e-6])
            normal = slope.T @ slope
            step = np.linalg.solve(normal + worst * np.diag(np.diag(normal)), -slope.T @ now)
            then = off(x + step, order)
            if then @ then < now @ now:
                better = now @ now - then @ then
                x, now, worst = x + step, then, worst * 0.3
                if better < 1e-6:
                    break
            else:
                worst *= 5
        if (best is None) or (now @ now < best[0] - 1e-6):
            best = (now @ now, x, order)
    unlikely, x, order = best
    found, table = guess(x)
    error = np.linalg.norm(found.pixels(table) - clicked[order], axis=1).max()
    if order != sorted(order):  # (they should have been clicked in the order in which they were shown)
        unlikely = unlikely * 4 + 20
    return found, error, float(np.linalg.norm(found.place - shown[0])), unlikely


def focal_of(photo):
    """The photo's focal length in pixels, as its file tells it, or that of a usual phone"""
    exif = photo.getexif().get_ifd(ExifTags.IFD.Exif)
    small = exif.get(ExifTags.Base.FocalLengthIn35mmFilm) or 26
    return small / 43.27 * math.hypot(*photo.size)


# ---------------------------------------------------------------------------------------------------------------------
# Putting the two together

def linear(c):
    return np.where(c <= 0.04045, c / 12.92, ((np.maximum(c, 0.04045) + 0.055) / 1.055) ** 2.4)


def coded(c):
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * np.maximum(c, 0.0031308) ** (1 / 2.4) - 0.055)


def combine(photo, picture, facts, camera):
    """The photo with the miniature in front of it"""
    width = min(WIDTH, photo.size[0])
    height = round(width * photo.size[1] / photo.size[0])
    scale = photo.size[0] / width
    photo = np.asarray(photo.convert("RGB").resize((width, height), Image.LANCZOS), np.float32) / 255

    # Where in the app's picture each pixel of the photo looks
    app = facts["camera"]
    app_axes = np.column_stack([app["right"], app["up"], app["back"]]).T
    axes = app_axes @ camera.turn
    x = ((np.arange(width) + 0.5) * scale - camera.size[0] / 2) / camera.focal
    y = -((np.arange(height) + 0.5) * scale - camera.size[1] / 2) / camera.focal
    x, y = np.meshgrid(x, y)
    # The app has drawn it from where the camera was shown, a centimeter or so beside its real place. That matters the more,
    # the closer something is: as close as the miniature's ground, and at most as far as the table reaches
    beside = app_axes @ (camera.place - app["place"])
    above = camera.place[1] - facts["miniature"]["place"][1]
    down = -(camera.turn[1, 0] * x + camera.turn[1, 1] * y - camera.turn[1, 2])
    reach = max(-camera.seen(facts["corners"])[:, 2])
    near = np.clip(down / above, 1 / reach, 3) if above > 0.05 else 1 / reach
    seen = [axes[k, 0] * x + axes[k, 1] * y - axes[k, 2] + beside[k] * near for k in range(3)]
    ahead = np.maximum(-seen[2], 1e-6)
    size = facts["size"]
    u = (seen[0] / ahead / facts["tangents"][0] + 1) / 2 * size[0] - 0.5
    v = (1 - seen[1] / ahead / facts["tangents"][1]) / 2 * size[1] - 0.5
    inside = (seen[2] < 0) & (u > 0) & (v > 0) & (u < size[0] - 1.001) & (v < size[1] - 1.001)

    # (the colors count as much as they cover. Mixed as light, as the headset does it)
    source = np.asarray(picture.convert("RGBA"), np.float32) / 255
    source = np.concatenate([linear(source[..., :3]) * source[..., 3:], source[..., 3:]], axis=-1)
    u, v = np.where(inside, u, 0), np.where(inside, v, 0)
    column, row = u.astype(int), v.astype(int)
    a, b = (u - column)[..., None].astype(np.float32), (v - row)[..., None].astype(np.float32)
    front = ((source[row, column] * (1 - a) + source[row, column + 1] * a) * (1 - b) +
             (source[row + 1, column] * (1 - a) + source[row + 1, column + 1] * a) * b) * inside[..., None]
    mixed = coded(front[..., :3] + linear(photo) * (1 - front[..., 3:]))
    return Image.fromarray((np.clip(mixed, 0, 1) * 255 + 0.5).astype(np.uint8))


def moved(before, now):
    """How far the picture has moved between two photos, in parts of their width: to the right, and down. (The player moves,
    too, but most of the room stays as it is)"""
    size = 1024, round(1024 * now.size[1] / now.size[0])
    a, b = (np.asarray(p.convert("L").resize(size, Image.BILINEAR), float) for p in (before, now))
    window = np.outer(np.hanning(size[1]), np.hanning(size[0]))
    f = np.fft.rfft2((b - b.mean()) * window) * np.conj(np.fft.rfft2((a - a.mean()) * window))
    down, right = np.unravel_index(np.argmax(np.fft.irfft2(f / np.maximum(np.abs(f), 1e-9))), size[::-1])
    return (right - size[0] * (right > size[0] / 2)) / size[0], (down - size[1] * (down > size[1] / 2)) / size[0]


def ask_for_corners(photo):
    """A window with the photo, for four clicks"""
    import tkinter
    from PIL import ImageTk
    window = tkinter.Tk()
    window.title("The table's corners, in the order you showed them (right click: back)")
    scale = min((window.winfo_screenwidth() - 80) / photo.size[0], (window.winfo_screenheight() - 160) / photo.size[1])
    small = photo.convert("RGB").resize((round(photo.size[0] * scale), round(photo.size[1] * scale)), Image.LANCZOS)
    shown = ImageTk.PhotoImage(small)
    canvas = tkinter.Canvas(window, width=small.size[0], height=small.size[1], cursor="crosshair")
    canvas.pack()
    corners = []

    def draw():
        canvas.delete("all")
        canvas.create_image(0, 0, anchor="nw", image=shown)
        for i, (x, y) in enumerate(corners):
            canvas.create_line(x - 12, y, x + 12, y, fill="red")
            canvas.create_line(x, y - 12, x, y + 12, fill="red")
            canvas.create_text(x + 14, y - 14, text=str(i + 1), fill="red", font=("Arial", 16))

    def click(event):
        corners.append((event.x, event.y))
        draw()
        if len(corners) == 4:
            window.after(400, window.destroy)

    def back(_):
        if corners:
            corners.pop()
            draw()

    canvas.bind("<Button-1>", click)
    canvas.bind("<Button-3>", back)
    draw()
    window.mainloop()
    if len(corners) != 4:
        raise ValueError("the table's four corners are needed")
    return [(x / scale, y / scale) for x, y in corners]


class Combiner:
    """Knows where the table's corners are in the photos, from the first one on"""

    def __init__(self, corners=None):
        self.given = corners
        self.first = None  # the first photo from this place of the camera, small

    def make(self, photo_path, picture_path, to):
        photo = Image.open(photo_path)
        focal = focal_of(photo)
        photo = ImageOps.exif_transpose(photo).convert("RGB")
        with open(os.path.splitext(picture_path)[0] + ".json", encoding="utf-8") as file:
            facts = json.load(file)

        def find(clicked):
            return find_camera(facts, clicked, focal, photo.size)

        nudged = 0, 0
        if self.first is not None:
            nudged = moved(self.first, photo) if photo.size == self.size else (1, 1)
            if math.hypot(*nudged) > 0.02:
                print("The camera has moved.")
                self.first = self.given = None
                nudged = 0, 0
        if self.first is None:
            clicked = self.given or ask_for_corners(photo)
            flipped = [(photo.size[0] - x, y) for x, y in clicked]
            self.mirrored = find(flipped)[3] < find(clicked)[3]
            if self.mirrored:
                print("The photo is a mirror image, as front cameras can save them. It's turned round. (If that's "
                      "wrong: were the corners clicked in the order in which they were shown?)")
            self.clicked = clicked
            self.first, self.size = photo.convert("L").resize((1024, 768), Image.BILINEAR), photo.size
        # (each time: the player may have turned the game's space with the Meta button in between)
        clicked = [(x + nudged[0] * photo.size[0], y + nudged[1] * photo.size[0]) for x, y in self.clicked]
        camera, error, far, _ = find([(photo.size[0] - x, y) for x, y in clicked] if self.mirrored else clicked)
        print(f"The table's corners fit to {error / photo.size[0] * 100:.2f} % of the photo's width; the camera is "
              f"{far * 100:.1f} cm from where it was shown.")
        if error > 0.02 * photo.size[0] or far > 0.1:
            print("That's a lot. Have the camera or the table been moved since they were shown?")
        if self.mirrored:
            photo = ImageOps.mirror(photo)
        combine(photo, Image.open(picture_path), facts, camera).save(to, quality=93)
        print("Finished:", to)


# ---------------------------------------------------------------------------------------------------------------------
# The two devices

def find_adb(given):
    home = os.path.expanduser("~")
    for path in (given, shutil.which("adb"), "C:/Program Files (x86)/Android/android-sdk/platform-tools/adb.exe",
                 home + "/AppData/Local/Android/Sdk/platform-tools/adb.exe", home + "/Android/Sdk/platform-tools/adb",
                 home + "/Library/Android/sdk/platform-tools/adb"):
        if path and os.path.exists(path):
            return path
    raise SystemExit("adb wasn't found. It's in Android's platform-tools; --adb tells where.")


class Device:
    def __init__(self, adb, serial, name):
        self.adb, self.serial, self.name = adb, serial, name
        self.connecting = threading.Lock()

    def start(self, *command, **more):
        return subprocess.Popen([self.adb, "-s", self.serial, *command], stdin=subprocess.DEVNULL, **more)

    def shell(self, command, seconds=15):
        return subprocess.run([self.adb, "-s", self.serial, "shell", command], stdin=subprocess.DEVNULL, text=True,
                              capture_output=True, encoding="utf-8", errors="replace", timeout=seconds).stdout

    def does(self, *command, seconds=60):
        """Whether adb could do that"""
        try:
            return subprocess.run([self.adb, *command], stdin=subprocess.DEVNULL, capture_output=True,
                                  timeout=seconds).returncode == 0
        except subprocess.TimeoutExpired:
            return False

    def pull(self, there, here):
        return self.does("-s", self.serial, "pull", there, here) and os.path.exists(here)

    def push(self, here, there):
        return self.does("-s", self.serial, "push", here, there)

    def there(self, seconds=0):
        """Whether it's connected. Over Wi-Fi (its serial number is an address then) a lost connection is made again. A
        headset that is taken off goes to sleep, and its Wi-Fi with it"""
        until, tried = time.monotonic() + seconds, False
        while True:
            with self.connecting:
                if self.does("-s", self.serial, "get-state", seconds=10):
                    return True
                if tried and time.monotonic() >= until:
                    return False
                if ":" in self.serial:
                    self.does("disconnect", self.serial, seconds=10)  # (adb may still hold on to the dead one)
                    self.does("connect", self.serial, seconds=30)
            tried = True
            time.sleep(1)


def find_devices(adb, headset, camera):
    """The headset is the one that says it's a Quest, the camera is the other one"""
    lines = subprocess.run([adb, "devices", "-l"], stdin=subprocess.DEVNULL, capture_output=True, text=True).stdout
    found = {}
    for line in lines.splitlines()[1:]:
        parts = line.split()
        if len(parts) >= 2:
            if parts[1] == "unauthorized":
                print("A device is connected, but USB debugging isn't allowed on it yet: look at its screen.")
            elif parts[1] == "device":
                model = next((p[6:] for p in parts if p.startswith("model:")), "?").replace("_", " ")
                found[parts[0]] = Device(adb, parts[0], model)
    # (one that is connected in both ways: Wi-Fi, so that its cable can go)
    wireless = {d.name for d in found.values() if ":" in d.serial}
    if not headset and not camera:
        found = {k: d for k, d in found.items() if (":" in d.serial) or (d.name not in wireless)}
    quests = [d for d in found.values() if (d.serial == headset if headset else "quest" in d.name.lower())]
    others = [d for d in found.values() if (d.serial == camera if camera else "quest" not in d.name.lower())]
    if len(quests) != 1 or len(others) != 1:
        names = ", ".join(f"{d.name} ({d.serial})" for d in found.values()) or "none"
        raise SystemExit(f"One headset and one phone or tablet are needed; connected: {names}. "
                         "(--headset and --camera choose, by serial number)")
    return quests[0], others[0]


class Phone:
    """Takes photos with the phone's own camera app, and shows finished pictures"""
    CAMERA = "android.media.action.STILL_IMAGE_CAMERA"
    PHOTOS = "ls -t /sdcard/DCIM/Camera/*.[jJ][pP]* /storage/*-*/DCIM/Camera/*.[jJ][pP]* 2>/dev/null"

    def __init__(self, device):
        self.device = device
        self.screen = threading.Lock()  # one thing at a time on its screen
        self.button = None  # where the camera app's button is on the screen
        self.keys = ["KEYCODE_CAMERA", "KEYCODE_VOLUME_UP"]  # without it: some camera apps know one of these
        self.app = device.shell(f"cmd package resolve-activity --brief -a {self.CAMERA} | tail -1").partition("/")[0]

    def newest(self):
        """The newest photo, with its size"""
        return self.device.shell(self.PHOTOS + " | head -1 | xargs stat -c '%s %n'").strip()

    def ready(self):
        """The camera app in front. If it's there already it's left alone: it may be set to the front camera"""
        self.device.there()
        front = self.device.shell("input keyevent KEYCODE_WAKEUP; wm dismiss-keyguard; dumpsys activity activities | "
                                  "grep -E -m1 'topResumedActivity|mResumedActivity'")
        if not self.app or f" {self.app}/" not in front:
            self.device.shell(f"am start -a {self.CAMERA}")

    def find_button(self):
        """(Samsung's camera app takes no notice of the keys)"""
        there = "/data/local/tmp/outside.xml"
        screen = self.device.shell(f"uiautomator dump {there} >/dev/null 2>&1 && cat {there}; rm -f {there}", 20)
        for part in re.findall(r"<node [^>]*>", screen):
            at = re.search(r'bounds="\[(\d+),(\d+)\]\[(\d+),(\d+)\]"', part)
            if at and re.search(r'(shutter_button|center_button)|content-desc="Take (picture|photo)', part):
                left, top, right, bottom = map(int, at.groups())
                self.button = (left + right) // 2, (top + bottom) // 2
                return

    def shoot(self, at):
        """Takes a photo at this time (time.monotonic()). Returns where it is on the phone, or None"""
        with self.screen:
            self.ready()
            before = self.newest()
            time.sleep(max(at - time.monotonic(), 0))
            ways = [f"keyevent {key}" for key in self.keys]
            if self.button:
                ways = [f"tap {self.button[0]} {self.button[1]}"]
            for way in ways:
                began, last = time.monotonic(), None
                self.device.shell("input " + way)
                patience = 14 if way == ways[-1] else 2  # (a self-timer takes up to 10 seconds)
                while time.monotonic() < began + patience:
                    time.sleep(0.3)
                    now = self.newest()
                    if now and now != before and now == last:  # (it's there, and written to its end)
                        if way != ways[0]:
                            print("This photo came 2 seconds late. The next ones will be in time.", flush=True)
                            self.keys.reverse()
                        elif time.monotonic() > began + 4:
                            print(f"The photo came {time.monotonic() - began:.0f} seconds late. Is the self-timer on "
                                  "in the phone's camera app? Better switch it off.", flush=True)
                        return now.split(None, 1)[1]
                    last = now
            self.find_button()  # (for the next one: perhaps the phone has been turned)
        return None

    def show(self, picture):
        there = "/storage/emulated/0/Pictures/Outside/" + os.path.basename(picture)
        with self.screen:
            self.device.shell("mkdir -p " + os.path.dirname(there))
            if not self.device.push(picture, there):
                return
            # The gallery opens what the phone's list of pictures knows. (Samsung's by its name, else the phone may ask
            # which app to use)
            told = self.device.shell("content call --uri content://media --method scan_file --arg " + there)
            found = re.search(r"content://media/\w+/images/media/\d+", told)
            if found:
                gallery = "com.sec.android.gallery3d"
                self.device.shell(f"am start -a android.intent.action.VIEW -t image/jpeg -d {found.group(0)} "
                                  f"$(pm path {gallery} >/dev/null && echo -p {gallery})")


def watch(options):
    headset, camera = find_devices(find_adb(options.adb), options.headset, options.camera)
    os.makedirs(options.folder, exist_ok=True)
    combiner = Combiner(options.corners)
    files = f"/sdcard/Android/data/{APP}/files/outside/"
    clock = datetime.datetime.strptime(headset.shell("date '+%Y-%m-%d %H:%M:%S'").strip(), "%Y-%m-%d %H:%M:%S")
    clock -= datetime.timedelta(seconds=time.monotonic())  # (the headset's own, which its log goes by)

    def follow(since):  # the headset's log from then on (time.monotonic())
        since = clock + datetime.timedelta(seconds=since)
        return headset.start("logcat", "-T", since.strftime("%m-%d %H:%M:%S.000"), "-v", "raw", "-s", "StarshipVR:I",
                             stdout=subprocess.PIPE, text=True, encoding="utf-8", errors="replace")

    began = time.monotonic()
    phone = Phone(camera)
    phone.ready()
    time.sleep(2)
    phone.find_button()
    log = follow(began)
    photos, started, saved, copied = {}, set(), set(), queue.Queue()
    print(f"Headset: {headset.name}. Camera: {camera.name}. Waiting for pictures (Ctrl+C ends it).", flush=True)

    def photograph(name, at):
        try:
            photos[name] = phone.shoot(at)
        except Exception as problem:
            print("The photo didn't work:", problem, flush=True)
            photos[name] = None

    def heard(line):
        words = line.split()
        if words[2:3] == ["in"]:
            if words[1] not in started:
                started.add(words[1])
                at = time.monotonic() + int(words[3]) / 1000 - options.early
                threading.Thread(target=photograph, args=(words[1], at), daemon=True).start()
                print(f"\n{words[1]}: hold still ...", flush=True)
        elif words[2:3] == ["saved"]:
            if words[1] not in saved:
                saved.add(words[1])
                threading.Thread(target=fetch, args=(words[1],), daemon=True).start()
        else:
            print(line.strip(), flush=True)

    def listen():  # (beside the rest: while a window asks for the table's corners, the player may take more pictures)
        nonlocal log
        last = time.monotonic()
        while True:
            for line in log.stdout:
                last = time.monotonic()
                if line.startswith("Outside:"):
                    heard(line)
            print("The connection to the headset is gone. Waiting for it ...", flush=True)
            headset.there(math.inf)
            print("It's back.", flush=True)
            log = follow(last - 1)  # (what it said meanwhile, too)

    def fetch(name):  # (at once: the player may take the headset off to click the corners, and it goes to sleep)
        here = os.path.join(options.folder, name)
        for _ in range(4):
            headset.there(math.inf)
            if all([headset.pull(files + name + kind, here + kind) for kind in (".png", ".json")]):
                break
        else:
            print("The app's picture couldn't be copied. It's still on the headset:", files + name + ".png", flush=True)
            return
        headset.does("-s", headset.serial, "shell", f"rm {files}{name}.png {files}{name}.json")  # (they're here now)
        until = time.monotonic() + 60  # (the phone may still be busy with the picture before)
        while name not in photos and time.monotonic() < until:
            time.sleep(0.1)
        there = photos.get(name)
        if there is None:
            print("There's no new photo. Is the phone's camera app open, and does it save its photos as JPG files?",
                  flush=True)
        elif not (camera.there(20) and camera.pull(there, here + "-photo.jpg")):
            print("The photo couldn't be copied:", there, flush=True)
        else:
            copied.put(here)

    threading.Thread(target=listen, daemon=True).start()
    try:
        while True:
            try:
                here = copied.get(timeout=0.5)
            except queue.Empty:
                continue
            try:
                combiner.make(here + "-photo.jpg", here + ".png", here + "-finished.jpg")
            except Exception as problem:
                print(f"That didn't work: {problem}. The photo and the app's picture are in the folder.", flush=True)
                continue
            try:
                if options.show:
                    phone.show(here + "-finished.jpg")
            except subprocess.SubprocessError:
                print("It couldn't be shown on the phone.")
            sys.stdout.flush()
    except KeyboardInterrupt:
        pass
    finally:
        log.terminate()


def main():
    sys.stdout.reconfigure(encoding="utf-8")

    def corner(text):
        return tuple(float(n) for n in text.split(","))

    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("what", nargs="*", help=argparse.SUPPRESS)
    parser.add_argument("--corners", type=corner, nargs=4, metavar="x,y", help="the table's corners in the photo")
    parser.add_argument("--headset", help="the headset's serial number (adb devices)")
    parser.add_argument("--camera", help="the phone's or tablet's serial number")
    parser.add_argument("--adb", help="where adb is")
    parser.add_argument("--show", action="store_true", help="show each finished picture on the phone, too")
    parser.add_argument("--early", type=float, default=0.5, help="how long the phone needs to take a photo (seconds)")
    options = parser.parse_args()
    if options.what[:1] == ["combine"]:
        if len(options.what) < 3:
            parser.error("combine needs a photo and at least one picture")
        combiner = Combiner(options.corners)
        try:
            for picture in options.what[2:]:
                combiner.make(options.what[1], picture, os.path.splitext(picture)[0] + "-finished.jpg")
        except (OSError, ValueError) as problem:
            sys.exit(f"That didn't work: {problem}.")
    else:
        options.folder = options.what[0] if options.what else "outside"
        watch(options)


if __name__ == "__main__":
    main()
