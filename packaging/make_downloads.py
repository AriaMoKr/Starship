"""Makes this fork's downloads. Python 3, nothing else needed; GitHub's build uses it too (.github/workflows/main.yml).

  make_downloads.py windows <folder> <out folder>   the folder with Starship.exe -> Starship-Co-op-v<version>-Windows.zip
  make_downloads.py linux <folder> <out folder>     the folder with starship.appimage -> Starship-Co-op-v<version>-Linux.tar.gz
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


def collect(folder, program):
    """Everything that belongs into a download: {name: contents}"""
    files = {n: read(folder, n) for n in (program, "config.yml", "gamecontrollerdb.txt", "starship.o2r")
             if n != "starship.o2r" or os.path.exists(os.path.join(folder, n))}
    for d, _, names in os.walk(os.path.join(folder, "assets")):
        for n in sorted(names):
            p = os.path.join(d, n)
            files[os.path.relpath(p, folder).replace("\\", "/")] = read(p)
    if "starship.o2r" in files:
        inside = zipfile.ZipFile(io.BytesIO(files["starship.o2r"])).namelist()
        if not any(n.startswith("shaders/") for n in inside) or len(inside) > 50:
            sys.exit(f"starship.o2r isn't the port's own file ({len(inside)} files in it)")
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


def licenses(build):
    share, deps = os.path.join(build, "vcpkg", "installed", "x64-windows-static", "share"), os.path.join(build, "_deps")
    found = [("libultraship", os.path.join(REPO, "libultraship", "LICENSE")),
             ("Fast3D, the renderer in libultraship", os.path.join(REPO, "libultraship", "src", "graphic", "Fast3D", "LICENSE.txt")),
             ("Torch", os.path.join(REPO, "tools", "Torch", "LICENSE")),
             ("StormLib", os.path.join(REPO, "tools", "Torch", "lib", "StormLib", "LICENSE"))]
    for n in ("bzip2", "fmt", "glew", "jsoncpp", "libogg", "libpng", "libvorbis", "libzip", "nlohmann-json", "openxr-loader", "sdl2",
              "spdlog", "tinyxml2", "zlib"):
        found.append((n, os.path.join(share, n, "copyright")))
    for n, f in (("dr_libs", "LICENSE"), ("imgui", "LICENSE.txt"), ("prism", "LICENSE"), ("threadpool", "LICENSE.txt"), ("yaml-cpp", "LICENSE")):
        found.append((n, os.path.join(deps, n + "-src", f)))
    own = [("SDL_GameControllerDB (gamecontrollerdb.txt)", "zlib license, https://github.com/mdqinc/SDL_GameControllerDB\n"),
           ("stb_image", "Public domain (or MIT), by Sean Barrett, https://github.com/nothings/stb\n"),
           ("sse2neon", "MIT license, https://github.com/DLTcollab/sse2neon (only in the app for the Quest)\n"),
           ("portable-file-dialogs", "WTFPL, by Sam Hocevar, https://github.com/samhocevar/portable-file-dialogs\n")]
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
    what = {"windows": windows, "linux": linux, "licenses": licenses}.get((sys.argv + [""])[1])
    if what is None or len(sys.argv) != (4 if what in (windows, linux) else 3):
        sys.exit(__doc__)
    if what in (windows, linux):
        os.makedirs(sys.argv[3], exist_ok=True)
    what(*sys.argv[2:])
