"""Run a packaged PSP Library build on Windows in a disposable PPSSPP installation.

Requires Python 3, websocket-client and Pillow. Never use an existing memory stick.
"""
import argparse
import ctypes as ct
from ctypes import wintypes as wt
from contextlib import contextmanager
import json
from pathlib import Path
import shutil
import socket
import subprocess
import tempfile
import time
from zipfile import ZipFile
import zlib

from PIL import Image
import websocket


user = ct.WinDLL("user32")
gdi = ct.WinDLL("gdi32")
user.SetProcessDPIAware()


def window_for(pid):
    windows = []

    @ct.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
    def visit(hwnd, _):
        owner = wt.DWORD()
        user.GetWindowThreadProcessId(hwnd, ct.byref(owner))
        if owner.value == pid and user.IsWindowVisible(hwnd):
            title = ct.create_unicode_buffer(256)
            user.GetWindowTextW(hwnd, title, len(title))
            if title.value.startswith("PPSSPP "):
                windows.append(hwnd)
        return True

    user.EnumWindows(visit, 0)
    return windows[0] if windows else None


def capture(hwnd):
    # Read only the test process's client area, even if another window covers it.
    rect = wt.RECT()
    user.GetClientRect(hwnd, ct.byref(rect))
    w, h = rect.right, rect.bottom
    assert (w, h) == (480, 272), f"Expected a 480x272 client, got {w}x{h}"
    dc = user.GetDC(hwnd)
    mem = gdi.CreateCompatibleDC(dc)
    bitmap = gdi.CreateCompatibleBitmap(dc, w, h)
    old = gdi.SelectObject(mem, bitmap)
    try:
        if not user.PrintWindow(hwnd, mem, 3):  # CLIENTONLY | RENDERFULLCONTENT
            raise RuntimeError("Could not capture PPSSPP")
        raw = ct.create_string_buffer(w * h * 4)
        if gdi.GetBitmapBits(bitmap, len(raw), raw) != len(raw):
            raise RuntimeError("Incomplete frame")
        return Image.frombytes("RGB", (w, h), raw.raw, "raw", "BGRX")
    finally:
        gdi.SelectObject(mem, old)
        gdi.DeleteObject(bitmap)
        gdi.DeleteDC(mem)
        user.ReleaseDC(hwnd, dc)


@contextmanager
def launch(root, output, label, title="PSP Library", app="GAME/PSPLIBRARY/EBOOT.PBP", system_language=1):
    with socket.socket() as probe:
        probe.bind(("127.0.0.1", 0))
        port = probe.getsockname()[1]
    stick = root / "memstick/PSP"
    ini = stick / "SYSTEM/ppsspp.ini"
    ini.parent.mkdir(exist_ok=True)
    ini.write_text(f"""[General]
FirstRun = False
WindowWidth = 496
WindowHeight = 331
RemoteDebuggerOnStartup = True
RemoteDebuggerLocal = True
RemoteISOPort = {port}
PauseOnLostFocus = False
CheckForNewVersion = False
[SystemParam]
GameLanguage = {system_language}
[Graphics]
InternalResolution = 1
GraphicsBackend = 2 (DIRECT3D11)
[Sound]
Enable = False
""")
    process = subprocess.Popen([root / "PPSSPPWindows64.exe", "--windowed",
                                "--log=" + str(output / f"{label}.log"),
                                stick / app], cwd=root)
    ws = None
    try:
        for _ in range(80):
            if process.poll() is not None:
                raise RuntimeError("PPSSPP exited during boot")
            try:
                ws = websocket.create_connection(f"ws://127.0.0.1:{port}/debugger",
                    subprotocols=["debugger.ppsspp.org"], suppress_origin=True, timeout=5)
                break
            except OSError:
                time.sleep(.15)
        if not ws:
            raise RuntimeError("PPSSPP did not start its debugger")
        time.sleep(4)  # let the initial log banner and progressive cover loads finish
        hwnd = window_for(process.pid)
        if not hwnd:
            raise RuntimeError("PPSSPP window missing")
        rect = wt.RECT()
        outer = wt.RECT()
        user.GetClientRect(hwnd, ct.byref(rect))
        user.GetWindowRect(hwnd, ct.byref(outer))
        if (rect.right, rect.bottom) != (480, 272):
            user.SetWindowPos(hwnd, 0, 0, 0, outer.right - outer.left + 480 - rect.right,
                              outer.bottom - outer.top + 272 - rect.bottom, 0x16)
            time.sleep(.5)

        def command(event, **args):
            ws.send(json.dumps(dict(event=event, ticket=1, **args)))
            while True:
                result = json.loads(ws.recv())
                if result.get("ticket") == 1:
                    if result["event"] != event:
                        raise RuntimeError(result)
                    return result

        def press(sequence):
            for button in sequence.split():
                command("input.buttons.press", button=button, duration=1)
                time.sleep(.30)

        def shot(name, sequence=""):
            press(sequence)
            frame = capture(hwnd)
            frame.save(output / (name + ".png"))
            assert frame.getcolors(20) is None, f"Empty frame at {name}"
            print(name, flush=True)
            return frame.tobytes()

        game = command("game.status")
        assert game["game"]["title"] == title and not game["paused"]
        yield shot, press, command
    finally:
        if ws:
            ws.close()
        if process.poll() is None:
            hwnd = window_for(process.pid)
            if hwnd:
                user.PostMessageW(hwnd, 0x0010, 0, 0)
            try:
                process.wait(timeout=4)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()


def database(path):
    body, checksum = path.read_bytes().rsplit(b"CHECKSUM ", 1)
    assert zlib.crc32(body) == int(checksum, 16)
    return body


def run(root, output):
    save = root / "memstick/PSP/SAVEDATA/PSPLIBRARY"
    config = save / "config.ini"
    demo = save / "demo.db"
    user_db = save / "library.db"
    with launch(root, output, "demo") as (shot, press, command):
        grid = shot("grid")
        assert b"GAMES 5\n" in database(demo)
        detail = shot("detail", "right cross")
        assert detail != grid
        menu = shot("menu", "triangle")
        stats = shot("statistics", "down cross")
        chart = shot("chart", "right")
        week = shot("chart-week", "square")
        assert week != chart
        shot("chart-month", "square")
        shot("chart-year", "square")
        shot("chart-today", "square")
        assert shot("chart-all", "square") == chart
        shot("calendar", "right")
        shot("records", "right")
        feed = shot("feed", "right")
        assert shot("feed-next", "down") != feed
        assert shot("feed-return", "up") == feed
        assert shot("overview-return", "right") == stats
        assert len({detail, menu, stats, shot("statistics-psp", "rtrigger")}) == 4
        assert shot("return", "circle") == detail
        assert shot("grid-return", "circle left") == grid
        listing = shot("list", "select")
        assert len({grid, listing, shot("time", "start"), shot("recent", "start")}) == 4
        assert shot("list-return", "start") == listing
        empty = shot("empty", "ltrigger")
        assert empty != listing and shot("empty-open", "cross") == empty
        assert shot("filter-return", "rtrigger") == listing
        psp = shot("psp-second", "rtrigger down")
        assert shot("filter-memory", "rtrigger ltrigger") == psp
        before_preview = shot("before-preview", "ltrigger select")
        press("triangle cross down down")
        palettes = set()
        for mode in ("dark", "light"):
            for accent in ("amber", "ocean", "mint", "forest", "violet", "rose", "crimson"):
                palettes.add(shot(f"{mode}-{accent}"))
                press("right")
            press("up rtrigger down")
        assert len(palettes) == 14
        assert shot("cancel", "circle") == before_preview and not config.exists()
        press("triangle cross down right down right down cross")
        assert config.read_text().splitlines() == ["version=1", "theme=light", "accent=ocean", "language=en"]
        press("cross square square")
        current = shot("history")
        assert b"SESSIONS 17\n" in database(demo)
        assert database(demo).splitlines()[-1].endswith(b"|45")
        assert shot("older", "right") != current
        assert shot("newer", "left") == current
        assert not user_db.exists()
        saved_grid = shot("saved", "circle up")
    with launch(root, output, "restart") as (shot, press, command):
        assert shot("reloaded") == saved_grid
        assert b"SESSIONS 17\n" in database(demo)
        # A directory at the temporary filename forces a failed save.
        blocked = save / "demo.db.tmp"
        blocked.mkdir()
        assert shot("save-error", "square") != saved_grid
        assert shot("save-rollback", "circle") == saved_grid
        assert b"SESSIONS 17\n" in database(demo)
        blocked.rmdir()

    original = demo.read_bytes()
    user_db.write_bytes(original)
    flag = save / "test100.flag"
    view = save / "view.ini"
    ordinary_view = view.read_bytes()
    flag.touch()
    with launch(root, output, "test100") as (shot, press, command):
        first = shot("test100")
        page = shot("page2", "down down")
        assert first != page and shot("page1", "up up") == first
        press("square")
        assert b"SESSIONS 301\n" in database(save / "test100.db")
        first_list = shot("test100-list", "select")
        command("input.buttons.send", buttons={"down": True})
        time.sleep(1.25)
        command("input.buttons.send", buttons={"down": False})
        time.sleep(.4)
        assert shot("repeat") != first_list
        command("input.buttons.send", buttons={"down": True})
        time.sleep(11)
        command("input.buttons.send", buttons={"down": False})
        time.sleep(.5)
        end = shot("last-page")
        assert shot("last-boundary", "down") == end and end != first_list
    flag.unlink()
    assert view.read_bytes() == ordinary_view
    assert user_db.read_bytes() == original and demo.read_bytes() == original
    with launch(root, output, "library") as (shot, press, command):
        personal = shot("library")
        assert personal != saved_grid and shot("no-test-write", "square") == personal
        assert user_db.read_bytes() == original
    user_db.rename(save / "library.db.bak")
    user_db.write_bytes(b"PSPLIB 2\nincomplete\n")
    with launch(root, output, "recovery") as (shot, press, command):
        recovered = shot("recovery")
        assert recovered != personal and recovered[:480*247*3] == personal[:480*247*3]
        assert shot("recovery-dismissed", "square") == personal
        assert shot("recovered-detail", "cross") != recovered
        assert (save / "library.db.bak").read_bytes() == original
    # Isolate image tests from the one-shot database recovery notice.
    user_db.write_bytes(original)
    config.write_text("invalid\n")
    covers = root / "memstick/PSP/GAME/PSPLIBRARY/covers"
    cover = covers / "aurora-quest.png"
    cover.write_bytes(cover.read_bytes()[:500])
    (covers / "neon-racers.png").write_bytes(b"bad header")
    with launch(root, output, "bad-png") as (shot, press, command):
        broken = shot("bad-png")
        assert broken[:480 * 3] == grid[:480 * 3]
        assert shot("bad-png-detail", "right cross") != broken
        assert shot("bad-png-return", "circle left") == broken

    # More distinct paths than cache slots. Round-trip a page after eviction.
    games = []
    for i in range(12):
        name = f"covers/fixture{i}.png"
        shutil.copyfile(covers / "ember-tactics.png", covers.parent / name)
        title = f"{i:02} Длинное название игры для PSP" if i % 2 == 0 else f"{i:02} A very long title with a final word that will wrap"
        games.append(f"G|{i:016X}|{title}|PSP|fixture{i}||0|0|0|0|1|{name}\n")
    body = ("PSPLIB 2\nGAMES 12\n" + "".join(games) + "SESSIONS 0\n").encode()
    user_db.write_bytes(body + f"CHECKSUM {zlib.crc32(body):08X}\n".encode())
    with launch(root, output, "covers") as (shot, press, command):
        first = shot("covers")
        press("down down")
        time.sleep(1)
        assert shot("covers-next") != first
        press("up up")
        time.sleep(1)
        assert shot("covers-return") == first
        titles = {shot("cyrillic", "cross"), shot("long-title", "circle right cross"),
                  shot("long-list", "circle select")}
        assert len(titles) == 3
        assert shot("no-time", "triangle down cross") not in titles
        # Set list, play time and PSP independently from the statistics filter.
        press("rtrigger circle start rtrigger up")
        time.sleep(.6)
        selected = shot("saved-view")
        assert view.read_text().splitlines() == [
            "version=1", "sort=time", "view=list", "filter=PSP", "stats=PS1"]
    with launch(root, output, "view-restart") as (shot, press, command):
        assert shot("restored-view") == selected
        saved = view.read_bytes()
        blocked = save / "view.ini.tmp"
        blocked.mkdir()
        shot("view-save-error", "start")
        assert view.read_bytes() == saved
        blocked.rmdir()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("ppsspp", type=Path, help="directory with PPSSPPWindows64.exe and assets")
    parser.add_argument("package", type=Path, help="psp-library-ppsspp.zip")
    parser.add_argument("output", type=Path, help="new directory for captures and logs")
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
    print("PPSSPP checks passed")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O so test assertions are enabled")
    main()
