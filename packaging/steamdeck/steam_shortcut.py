#!/usr/bin/env python3
"""Add (or remove) Starship: Co-op Unleashed as a non-Steam game, set to run with Proton.

Steam must be closed while this runs: it rewrites these files when it exits.
  python3 steam_shortcut.py add    <install dir> [--steam <steam dir>]
  python3 steam_shortcut.py remove <install dir> [--steam <steam dir>]
  python3 steam_shortcut.py selftest <copy of shortcuts.vdf> [<copy of config.vdf>]
"""
import os
import re
import shutil
import struct
import sys
import zlib

APP_NAME = "Starship: Co-op Unleashed"
EXE_NAME = "Starship.exe"
PROTON = "proton_experimental"


# ---- binary KeyValues (shortcuts.vdf) -------------------------------------------------------------------------------
def _cstr(data, i):
    j = data.index(b"\x00", i)
    return data[i:j], j + 1


def read_map(data, i=0):
    items = []
    while True:
        t = data[i]
        i += 1
        if t == 8:
            return items, i
        key, i = _cstr(data, i)
        if t == 0:
            val, i = read_map(data, i)
        elif t == 1:
            val, i = _cstr(data, i)
        elif t in (2, 3, 4, 6):
            val, i = data[i:i + 4], i + 4
        elif t in (7, 10):
            val, i = data[i:i + 8], i + 8
        else:
            raise ValueError("unknown entry type %d in shortcuts.vdf; leaving it untouched" % t)
        items.append([t, key, val])


def write_map(items):
    out = bytearray()
    for t, key, val in items:
        out.append(t)
        out += key + b"\x00"
        if t == 0:
            out += write_map(val)
        else:
            out += val
            if t == 1:
                out.append(0)
    out.append(8)
    return bytes(out)


def child(items, key):
    key = key.encode() if isinstance(key, str) else key
    for it in items:
        if it[1].lower() == key.lower():
            return it
    return None


def shortcut_appid(quoted_exe, name):
    return (zlib.crc32((quoted_exe + name).encode("utf-8")) & 0xFFFFFFFF) | 0x80000000


def _is_ours(entry, exe):
    ex = child(entry[2], "Exe")
    return ex is not None and ex[2].decode("utf-8", "replace").strip('"') == exe


def _write_safely(path, items):
    data = write_map(items)
    read_map(data)  # must read back before we touch the real file
    if os.path.exists(path) and not os.path.exists(path + ".bak-starship-coop"):
        shutil.copy2(path, path + ".bak-starship-coop")
    with open(path + ".tmp", "wb") as f:
        f.write(data)
    os.replace(path + ".tmp", path)


def add_shortcut(vdf, exe, start_dir):
    """Returns the shortcut's appid (added now or already there)."""
    items = read_map(open(vdf, "rb").read())[0] if os.path.exists(vdf) else []
    sc = child(items, "shortcuts")
    if sc is None:
        sc = [0, b"shortcuts", []]
        items.append(sc)
    q = '"%s"' % exe
    for e in sc[2]:
        if _is_ours(e, exe):
            aid = child(e[2], "appid")
            return struct.unpack("<I", aid[2])[0] if aid else shortcut_appid(q, APP_NAME)
    idx = max([int(e[1]) for e in sc[2] if e[1].isdigit()] + [-1]) + 1
    appid = shortcut_appid(q, APP_NAME)
    S = lambda k, v: [1, k.encode(), v.encode("utf-8")]
    I = lambda k, v: [2, k.encode(), struct.pack("<I", v)]
    sc[2].append([0, str(idx).encode(), [
        I("appid", appid), S("AppName", APP_NAME), S("Exe", q), S("StartDir", '"%s"' % start_dir),
        S("icon", ""), S("ShortcutPath", ""), S("LaunchOptions", ""),
        I("IsHidden", 0), I("AllowDesktopConfig", 1), I("AllowOverlay", 1), I("OpenVR", 0), I("Devkit", 0),
        S("DevkitGameID", ""), I("DevkitOverrideAppID", 0), I("LastPlayTime", 0), S("FlatpakAppID", ""),
        [0, b"tags", []],
    ]])
    _write_safely(vdf, items)
    return appid


def remove_shortcut(vdf, exe):
    if not os.path.exists(vdf):
        return []
    items = read_map(open(vdf, "rb").read())[0]
    sc = child(items, "shortcuts")
    if sc is None:
        return []
    gone = [e for e in sc[2] if _is_ours(e, exe)]
    if not gone:
        return []
    sc[2] = [e for e in sc[2] if not _is_ours(e, exe)]
    for n, e in enumerate(sc[2]):
        e[1] = str(n).encode()
    _write_safely(vdf, items)
    ids = []
    for e in gone:
        aid = child(e[2], "appid")
        if aid:
            ids.append(struct.unpack("<I", aid[2])[0])
    return ids


# ---- text KeyValues (config/config.vdf): run the shortcut with Proton ----------------------------------------------
def set_proton(config_vdf, appid, tool=PROTON):
    text = open(config_vdf, encoding="utf-8", newline="").read()
    entry = '\n\t\t\t\t\t"%d"\n\t\t\t\t\t{\n\t\t\t\t\t\t"name"\t\t"%s"\n\t\t\t\t\t\t"config"\t\t""\n' \
            '\t\t\t\t\t\t"priority"\t\t"250"\n\t\t\t\t\t}' % (appid, tool)
    if re.search(r'"%d"\s*\{\s*"name"' % appid, text):
        return False  # already mapped
    m = re.search(r'"CompatToolMapping"\s*\{', text, re.IGNORECASE)
    if m:
        text = text[:m.end()] + entry + text[m.end():]
    else:
        m = re.search(r'"Valve"\s*\{\s*"Steam"\s*\{', text, re.IGNORECASE)
        if not m:
            raise ValueError("couldn't find where to put the Proton setting in config.vdf")
        text = text[:m.end()] + '\n\t\t\t\t"CompatToolMapping"\n\t\t\t\t{' + entry + '\n\t\t\t\t}' + text[m.end():]
    if not os.path.exists(config_vdf + ".bak-starship-coop"):
        shutil.copy2(config_vdf, config_vdf + ".bak-starship-coop")
    with open(config_vdf + ".tmp", "w", encoding="utf-8", newline="") as f:
        f.write(text)
    os.replace(config_vdf + ".tmp", config_vdf)
    return True


def unset_proton(config_vdf, appid):
    if not os.path.exists(config_vdf):
        return
    text = open(config_vdf, encoding="utf-8", newline="").read()
    new = re.sub(r'\s*"%d"\s*\{[^{}]*\}' % appid, "", text, count=1)
    if new != text:
        with open(config_vdf + ".tmp", "w", encoding="utf-8", newline="") as f:
            f.write(new)
        os.replace(config_vdf + ".tmp", config_vdf)


# ---- main ---------------------------------------------------------------------------------------------------------
def find_steam():
    for p in ("~/.local/share/Steam", "~/.steam/steam", "~/.steam/root",
              "~/.var/app/com.valvesoftware.Steam/.local/share/Steam"):
        p = os.path.realpath(os.path.expanduser(p))
        if os.path.isdir(os.path.join(p, "userdata")):
            return p
    return None


def accounts(steam):
    ud = os.path.join(steam, "userdata")
    return [os.path.join(ud, d, "config") for d in sorted(os.listdir(ud))
            if d.isdigit() and d != "0" and os.path.isdir(os.path.join(ud, d, "config"))]


def main(argv):
    if len(argv) >= 2 and argv[0] == "selftest":
        vdf = argv[1]
        orig = open(vdf, "rb").read()
        print("round trip identical:", write_map(read_map(orig)[0]) == orig)
        exe = "/home/deck/Games/Starship-Coop/Starship.exe"
        a1 = add_shortcut(vdf, exe, os.path.dirname(exe))
        a2 = add_shortcut(vdf, exe, os.path.dirname(exe))
        n = len(child(read_map(open(vdf, "rb").read())[0], "shortcuts")[2])
        print("appid", a1, "same on second add:", a1 == a2, "entries now:", n)
        if len(argv) >= 3:
            print("proton set:", set_proton(argv[2], a1), "again:", set_proton(argv[2], a1))
            unset_proton(argv[2], a1)
        print("removed:", remove_shortcut(vdf, exe))
        print("back to original:", open(vdf, "rb").read() == orig)
        return 0

    if len(argv) < 2 or argv[0] not in ("add", "remove"):
        print(__doc__)
        return 2
    install_dir = os.path.realpath(os.path.expanduser(argv[1]))
    exe = os.path.join(install_dir, EXE_NAME)
    steam = argv[argv.index("--steam") + 1] if "--steam" in argv else find_steam()
    if not steam:
        print("Steam wasn't found.")
        return 3
    cfgs = accounts(steam)
    if not cfgs:
        print("No Steam account has signed in on this machine yet.")
        return 4
    config_vdf = os.path.join(steam, "config", "config.vdf")
    for cfg in cfgs:
        vdf = os.path.join(cfg, "shortcuts.vdf")
        if argv[0] == "add":
            appid = add_shortcut(vdf, exe, install_dir)
            if os.path.exists(config_vdf):
                set_proton(config_vdf, appid)
            print("added to Steam account", os.path.basename(os.path.dirname(cfg)), "appid", appid)
        else:
            for appid in remove_shortcut(vdf, exe):
                unset_proton(config_vdf, appid)
            print("removed from Steam account", os.path.basename(os.path.dirname(cfg)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
