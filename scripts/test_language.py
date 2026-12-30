"""Bilingual UI and persistence checks in a disposable PPSSPP installation."""
import argparse
from pathlib import Path
import shutil
import struct
import tempfile
from zipfile import ZipFile
import zlib

from test_ppsspp import launch


def landscape_png(interlaced):
    # Synthetic 144x80 PSP landscape to exercise the ICON0 aspect ratio.
    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data))

    def pixel(x, y):
        if y > min(26 + abs(x-34)*.6, 34 + abs(x-116)*.45):
            return bytes((12, 36, 56))
        if y > min(30 + abs(x-60)*.42, 21 + abs(x-137)*.62):
            return bytes((36, 89, 107))
        if (x-90)**2 + (y-31)**2 < 17**2:
            return bytes((255, 219, 135))
        return bytes((42 + min(y*4, 210), 63 + min(y*2, 118), 133 + y//4))
    # Encode the same pixels in plain scanlines and in the seven Adam7 passes.
    passes = [(0, 0, 8, 8), (4, 0, 8, 8), (0, 4, 4, 8), (2, 0, 4, 4),
              (0, 2, 2, 4), (1, 0, 2, 2), (0, 1, 1, 2)] if interlaced else [(0, 0, 1, 1)]
    raw = b"".join(b"\0" + b"".join(pixel(x, y) for x in range(x0, 144, dx))
                   for x0, y0, dx, dy in passes for y in range(y0, 80, dy))
    header = struct.pack(">IIBBBBB", 144, 80, 8, 2, 0, 0, int(interlaced))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header)
            + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


def prepare(save):
    (save / "icons").mkdir()
    (save / "icons/landscape.png").write_bytes(landscape_png(False))
    start = 1735689600
    names = [("Alpine Echo: The Northern Expedition", "PSP", "ms0:/PSP/SAVEDATA/PSPLIBRARY/icons/landscape.png"),
             ("Aurora Quest", "PS1", "covers/aurora-quest.png"),
             ("Ember Tactics", "GBA", "covers/ember-tactics.png"),
             ("Neon Racers", "PSP", "covers/neon-racers.png"),
             ("По ту сторону реки", "SNES", ""),
             ("Сад забытых воспоминаний", "GB", "")]
    games, sessions = [], []
    for i, (name, platform, path) in enumerate(names):
        times = [[177, 367, 40, 1124, 900], [177], [64927], [7272], [7810], [52]][i]
        first = start + i * 86400
        last = first + (len(times)-1) * 3600
        games.append(f"G|{i:016X}|{name}|{platform}|key{i}||{sum(times)}|{len(times)}|{first}|{last}|1|{path}\n")
        for j, seconds in enumerate(times):
            t = first + 3600 * j
            sessions.append(f"S|{i:016X}|{t}|{t+seconds}|{seconds}\n")
    body = ("PSPLIB 2\nGAMES 6\n" + "".join(games) + f"SESSIONS {len(sessions)}\n" + "".join(sessions)).encode()
    return body + f"CHECKSUM {zlib.crc32(body):08X}\n".encode()


def run(root, output):
    save = root / "memstick/PSP/SAVEDATA/PSPLIBRARY"
    db = save / "library.db"
    fixture = prepare(save)
    db.write_bytes(fixture)
    config = save / "config.ini"
    legacy = b"version=1\ntheme=dark\naccent=amber\n"
    config.write_bytes(legacy)
    with launch(root, output, "language") as (shot, press, command):
        en = shot("en-grid")
        en_settings = shot("en-settings", "triangle cross")
        assert shot("ru-preview", "right") != en_settings
        assert shot("cancel-language", "circle") == en and config.read_bytes() == legacy
        shot("ru-settings", "triangle cross left down down")
        shot("ru-apply", "down")
        ru = shot("ru-grid", "cross")
        assert ru != en and config.read_bytes() == legacy + b"language=ru\n", config.read_bytes()
        shot("ru-list", "select")
        wide = shot("ru-wide", "select cross")
        shot("ru-earlier", "right")
        shot("ru-portrait", "circle right cross")
        shot("ru-menu", "triangle")
        shot("ru-stats", "down cross")
        chart = shot("ru-chart", "right")
        month = shot("ru-calendar", "right")
        assert shot("ru-last-month", "up") != month
        assert shot("ru-this-month", "down") == month
        shot("ru-records", "right")
        feed = shot("ru-feed", "right")
        assert shot("ru-older", "down") != feed
        assert shot("ru-newer", "up") == feed
        assert shot("ru-chart-return", "right right") == chart
        shot("ru-week", "square")
        shot("ru-month", "square")
        shot("ru-year", "square")
        shot("ru-today", "square")
        assert shot("ru-all", "square") == chart
        shot("ru-empty", "circle circle ltrigger")
        shot("ru-light", "rtrigger triangle cross down right down right")
        shot("ru-cancel", "triangle")
    icon = save / "icons/landscape.png"
    icon.write_bytes(landscape_png(True))
    with launch(root, output, "restart") as (shot, press, command):
        assert shot("ru-restart") == ru
        assert shot("ru-adam7", "cross") == wide
        press("circle")
        temp = save / "config.ini.tmp"
        temp.mkdir()
        shot("save-error", "triangle cross down down down cross")
        assert config.read_bytes() == legacy + b"language=ru\n"
        temp.rmdir()
        assert shot("save-cancel", "circle") == ru
        assert shot("en-restored", "triangle cross right down down down cross") == en
        assert config.read_bytes() == legacy + b"language=en\n"
    with launch(root, output, "explicit", system_language=8) as (shot, press, command):
        assert shot("forced-en") == en
    config.write_bytes(legacy)
    with launch(root, output, "auto", system_language=8) as (shot, press, command):
        assert shot("auto-ru") == ru
        assert config.read_bytes() == legacy
    # Only the landscape rectangle should change when the preview disappears.
    icon.unlink()
    with launch(root, output, "missing", system_language=8) as (shot, press, command):
        blank = shot("ru-missing")
        assert blank != ru
        for y in range(272):
            start = y * 480 * 3
            left, right = (14, 111) if 47 <= y < 100 else (0, 0)
            assert blank[start:start+left*3] == ru[start:start+left*3]
            assert blank[start+right*3:start+480*3] == ru[start+right*3:start+480*3]
    icon.write_bytes(landscape_png(True)[:80])
    with launch(root, output, "truncated", system_language=8) as (shot, press, command):
        assert shot("ru-truncated") == blank
    assert db.read_bytes() == fixture
    print("Bilingual checks passed")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O")
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("ppsspp", "package", "output"):
        parser.add_argument(key, type=Path)
    args = parser.parse_args()
    output = args.output.resolve()
    output.mkdir(parents=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        root = Path(tmp)
        shutil.copy2(args.ppsspp / "PPSSPPWindows64.exe", root)
        shutil.copytree(args.ppsspp / "assets", root / "assets")
        with ZipFile(args.package) as package:
            package.extractall(root / "memstick")
        run(root, output)
