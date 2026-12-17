"""Builds the Steam Deck / Linux package: make_tarball.py <payload dir> <packaging dir> <version> <out.tar.gz>

Scripts get mode 0755 so install.sh can be double-clicked after extracting; everything else 0644.
"""
import io
import os
import sys
import tarfile
import time

payload, packaging, version, out = sys.argv[1:5]
root = "Starship-Coop-Unleashed-SteamDeck-Linux"
now = int(time.time())


def add(t, data, arc, mode):
    ti = tarfile.TarInfo(f"{root}/{arc}")
    ti.size = len(data)
    ti.mode = mode
    ti.mtime = now
    t.addfile(ti, io.BytesIO(data))


def read(p):
    with open(p, "rb") as f:
        return f.read()


with tarfile.open(out, "w:gz") as t:
    for f in ["install.sh", "uninstall.sh", "steam_shortcut.py"]:
        data = read(os.path.join(packaging, "steamdeck", f)).replace(b"\r\n", b"\n")
        add(t, data, f, 0o755)
    add(t, read(os.path.join(packaging, "README.txt")), "README.txt", 0o644)
    add(t, read(os.path.join(packaging, "..", "LICENSE.md")), "LICENSE.md", 0o644)
    add(t, (version + "\n").encode(), "VERSION", 0o644)
    for d, _, files in os.walk(payload):
        for f in sorted(files):
            p = os.path.join(d, f)
            rel = os.path.relpath(p, payload).replace("\\", "/")
            add(t, read(p), f"game/{rel}", 0o644)

print(f"{out}: {len(tarfile.open(out).getnames())} files")
