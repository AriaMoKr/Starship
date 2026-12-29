"""Makes this fork's downloads. Python 3, nothing else needed; GitHub's build uses it too (.github/workflows/main.yml).

  make_downloads.py windows <folder> <out folder>   the folder with Starship.exe -> Starship-Co-op-v<version>-Windows.zip
  make_downloads.py linux <folder> <out folder>     the folder with starship.appimage -> Starship-Co-op-v<version>-Linux.tar.gz
  make_downloads.py android <folder> <out folder>   the folder android after its build -> the apps for the Quest and for phones and
                                                    tablets, looked through and named for a release. Needs Android's build tools
                                                    (ANDROID_HOME) and Java
  make_downloads.py licenses <build folder>         writes packaging/THIRD-PARTY-LICENSES.txt again (needs a Windows build
                                                    folder; only when a library was added or updated)

The version is COOP_VERSION in include/coop_version.h. Nothing made from a ROM and nothing of a player's goes in: only the
files named below are taken, and starship.o2r (the port's own files) is looked through.
"""
import hashlib
import io
import os
import re
import subprocess
import sys
import tarfile
import time
import zipfile

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
NAME = "Starship-Co-op"

# Module of the Android project: its ID, and what's behind the version in the download's name
APPS = {"app": ("io.github.ariamokr.starship", NAME, "Quest3"), "mobile": ("io.github.ariamokr.starship.mobile", NAME, "Android"),
        "view": ("io.github.ariamokr.starship.view", "Starship-Live-View", "Android")}
# The certificate (SHA-256) of the key that these apps are signed with. It isn't a secret, every one of them has it inside. A device
# takes an update only from the same key: signed with another one, a release could never update anybody's app. Whoever makes
# their own version needs an own key and an own ID, and puts them here
APPS_KEY = "fc6703c4e99657ce91c4eef8a956226a1ed4a9bea06737c50734c55718f554e2"


def read(*path):
    with open(os.path.join(*path), "rb") as f:
        return f.read()


def version():
    text = read(REPO, "include", "coop_version.h").decode("utf-8")
    return re.search(r'^#define COOP_VERSION "([^"]+)"', text, re.M)[1]


def when():
    """The commit's time, so that the same commit gives the same file"""
    try:
        return int(subprocess.check_output(["git", "-C", REPO, "log", "-1", "--format=%ct"], stderr=subprocess.DEVNULL))
    except (OSError, subprocess.CalledProcessError, ValueError):
        return int(time.time())


def port_files(data):
    """Stops if this starship.o2r isn't the port's own"""
    inside = zipfile.ZipFile(io.BytesIO(data)).namelist()
    if not any(n.startswith("shaders/") for n in inside) or len(inside) > 50:
        sys.exit(f"starship.o2r isn't the port's own file ({len(inside)} files in it)")


def collect(folder, program):
    """Everything that belongs into a download: {name: contents}"""
    files = {n: read(folder, n) for n in (program, "config.yml", "gamecontrollerdb.txt", "starship.o2r")
             if n != "starship.o2r" or os.path.exists(os.path.join(folder, n))}
    for d, _, names in os.walk(os.path.join(folder, "assets")):
        for n in sorted(names):
            p = os.path.join(d, n)
            files[os.path.relpath(p, folder).replace("\\", "/")] = read(p)
    if "starship.o2r" in files:
        port_files(files["starship.o2r"])
    for n in files:
        if n.startswith("assets/") and not n.endswith((".yaml", ".yml")):
            sys.exit(f"{n}: only the recipes for reading a ROM belong into assets")
    files["README.txt"] = read(REPO, "packaging", "README-downloads.txt").replace(b"@VERSION@", version().encode())
    files["LICENSE.txt"] = read(REPO, "LICENSE.md")
    files["THIRD-PARTY-LICENSES.txt"] = read(REPO, "packaging", "THIRD-PARTY-LICENSES.txt")
    return dict(sorted(files.items(), key=lambda f: f[0].lower()))


def say(path, count):
    print(f"{path}: {count} files, {os.path.getsize(path):,} bytes, sha256 {hashlib.sha256(read(path)).hexdigest()}")


def windows(folder, out):
    files, path = collect(folder, "Starship.exe"), os.path.join(out, f"{NAME}-v{version()}-Windows.zip")
    stamp = time.gmtime(when())[:6]
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for name, data in files.items():
            if name in ("README.txt", "LICENSE.txt", "THIRD-PARTY-LICENSES.txt"):
                data = data.replace(b"\r\n", b"\n").replace(b"\n", b"\r\n")
            entry = zipfile.ZipInfo(name, stamp)
            entry.compress_type = zipfile.ZIP_DEFLATED
            entry.external_attr = 0o644 << 16
            z.writestr(entry, data)
    say(path, len(files))


def linux(folder, out):
    files, path = collect(folder, "starship.appimage"), os.path.join(out, f"{NAME}-v{version()}-Linux.tar.gz")
    files["start.sh"] = read(REPO, "packaging", "start-linux.sh")
    with tarfile.open(path, "w:gz") as t:
        for name, data in files.items():
            entry = tarfile.TarInfo(f"{NAME}/{name}")
            entry.size, entry.mtime = len(data), when()
            entry.mode = 0o755 if name.endswith((".appimage", ".sh")) else 0o644  # (a zip from GitHub's page loses that)
            t.addfile(entry, io.BytesIO(data))
    say(path, len(files))


def tool(*command):
    done = subprocess.run(command, capture_output=True, text=True, encoding="utf-8", errors="replace")
    if done.returncode:
        sys.exit(f"{os.path.basename(command[0])}: {(done.stderr or done.stdout).strip()[:1000]}")
    return done.stdout


def android(folder, out):
    tools = sorted(os.listdir(os.path.join(os.environ["ANDROID_HOME"], "build-tools")))
    tools = os.path.join(os.environ["ANDROID_HOME"], "build-tools", "34.0.0" if "34.0.0" in tools else tools[-1])
    java = os.path.join(os.environ["JAVA_HOME"], "bin", "java") if os.environ.get("JAVA_HOME") else "java"
    ready = []
    for module, (ident, name, kind) in APPS.items():
        path = os.path.join(folder, module, "build", "outputs", "apk", "release", f"{module}-release.apk")
        about = tool(os.path.join(tools, "aapt2"), "dump", "badging", path)
        is_it = re.search(r"^package: name='([^']*)' versionCode='\d+' versionName='([^']*)'", about, re.M)
        if not is_it or is_it.groups() != (ident, version()):
            sys.exit(f"{path}: {is_it and is_it.groups()} instead of {(ident, version())}")
        if "application-debuggable" in about:
            sys.exit(f"{path} is a debugging version")
        signed = re.findall(r"certificate SHA-256 digest: (\w+)",
                            tool(java, "-jar", os.path.join(tools, "lib", "apksigner.jar"), "verify", "--print-certs", path))
        if set(signed) != {APPS_KEY}:
            sys.exit(f"{path} is signed with another key than the apps that people have ({', '.join(signed)})")
        with zipfile.ZipFile(path) as z:
            strange = [n for n in z.namelist() if re.search(r"sf64|\.(z64|n64|v64|sav|ra0)$|\.cfg\.json$", n, re.I)]
            if strange:
                sys.exit(f"{path}: this doesn't belong into a download: {strange}")
            if module != "view":
                port_files(z.read("assets/starship.o2r"))
            count = len(z.namelist())
        ready.append((path, os.path.join(out, f"{name}-v{version()}-{kind}.apk"), count))
    for path, to, count in ready:  # (all of them or none)
        with open(to, "wb") as f:
            f.write(read(path))
        say(to, count)


def from_header(path, first, last):
    """The license at the top of a source file: from the line with the first text to the one with the last, without the comment's marks"""
    lines = read(path).decode("utf-8", "replace").replace("\r\n", "\n").split("\n")
    start = next(i for i, line in enumerate(lines) if first in line)
    end = next(i for i, line in enumerate(lines) if i >= start and last in line)
    return "\n".join(re.sub(r"^\s*(//+|/\*|\*/)\s?", "", line).rstrip() for line in lines[start:end + 1])


def licenses(build):
    share, deps = os.path.join(build, "vcpkg", "installed", "x64-windows-static", "share"), os.path.join(build, "_deps")
    found = [("libultraship", os.path.join(REPO, "libultraship", "LICENSE")),
             ("Fast3D, the renderer in libultraship", os.path.join(REPO, "libultraship", "src", "graphic", "Fast3D", "LICENSE.txt")),
             ("Torch", os.path.join(REPO, "tools", "Torch", "LICENSE"))]
    # (Torch's StormLib isn't built in, and nothing uses vcpkg's libpng)
    for n in ("bzip2", "fmt", "glew", "jsoncpp", "libogg", "libvorbis", "libzip", "nlohmann-json", "openxr-loader", "sdl2", "spdlog",
              "tinyxml2", "zlib"):
        found.append((n, os.path.join(share, n, "copyright")))
    for n, f in (("dr_libs", "LICENSE"), ("imgui", "LICENSE.txt"), ("prism", "LICENSE"), ("threadpool", "LICENSE.txt"), ("yaml-cpp", "LICENSE")):
        found.append((n, os.path.join(deps, n + "-src", f)))
    own = [("SDL_GameControllerDB (gamecontrollerdb.txt)", "zlib license, https://github.com/mdqinc/SDL_GameControllerDB\n"),
           ("stb_image", "Public domain (or MIT), by Sean Barrett, https://github.com/nothings/stb\n"),
           ("sse2neon", "MIT license, https://github.com/DLTcollab/sse2neon (only in the Android apps)\n"),
           ("portable-file-dialogs", "WTFPL, by Sam Hocevar, https://github.com/samhocevar/portable-file-dialogs\n"),
           ("Zstandard, libbsd, libmd, libXau and libXdmcp", "Only in the Linux version, which holds the license texts itself: start\n"
            "\"starship.appimage --appimage-extract\" and look into squashfs-root/usr/share/doc.\n"
            "Zstandard: BSD license, https://github.com/facebook/zstd\n"
            "libbsd: BSD, ISC and similar licenses, https://libbsd.freedesktop.org\n"
            "libmd: BSD, ISC and similar licenses, https://www.hadrons.org/software/libmd\n"
            "libXau, libXdmcp: MIT license of The Open Group, https://gitlab.freedesktop.org/xorg/lib\n")]
    # Single files in Torch and libultraship. Some have their license at the top, the others name one
    torch, general = os.path.join(REPO, "tools", "Torch", "lib"), os.path.join(REPO, "packaging", "licenses")
    own += [("CLI11", from_header(os.path.join(torch, "CLI11.hpp"), "CLI11 2.3.2 Copyright", "POSSIBILITY OF SUCH DAMAGE.") + "\n"),
            ("miniz-cpp, with miniz (public domain)",
             from_header(os.path.join(torch, "miniz", "zip_file.hpp"), "Copyright (c) 2014-2017 Thomas Fussell", "@license") + "\n"),
            ("StrHash64", from_header(os.path.join(REPO, "libultraship", "src", "utils", "StrHash64.cpp"),
                                      "Copyright (c) 2006 Anton Samokhvalov", "POSSIBILITY OF SUCH DAMAGE.") + "\n"),
            ("Font Awesome 4 (the icons in the menu)", "Copyright Dave Gandy, https://fontawesome.com/v4/\n"
             "This Font Software is licensed under the SIL Open Font License, Version 1.1.\n\n"
             + read(os.path.join(general, "OFL-1.1.txt")).decode("utf-8")),
            ("Chocobo1/Hash (SHA-1, to recognize the ROM)", "Copyright 2017-2020 by Mike Tzou (Chocobo1), https://github.com/Chocobo1/Hash\n"
             "Licensed under the GNU General Public License 3 or later. The sources of this program are at\n"
             "https://github.com/AriaMoKr/Starship, and those of that library in its submodule tools/Torch.\n\n" + read(os.path.join(general, "GPL-3.0.txt")).decode("utf-8"))]
    line = "=" * 78
    text = ["Starship Co-op is built with the work of others. The game itself is CC0 (LICENSE.txt). These\n"
            "libraries are in the program, each under its own license.\n"]
    for name, path in found:
        body = read(path).decode("utf-8", "replace").replace("\r\n", "\n").strip()
        text.append(f"{line}\n{name}\n{line}\n\n{body}\n")
    text += [f"{line}\n{name}\n{line}\n\n{body}" for name, body in own]
    with open(os.path.join(REPO, "packaging", "THIRD-PARTY-LICENSES.txt"), "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(text))
    print(len(found) + len(own), "libraries")


if __name__ == "__main__":
    what = {"windows": windows, "linux": linux, "android": android, "licenses": licenses}.get((sys.argv + [""])[1])
    if what is None or len(sys.argv) != (3 if what is licenses else 4):
        sys.exit(__doc__)
    if what is not licenses:
        os.makedirs(sys.argv[3], exist_ok=True)
    what(*sys.argv[2:])
