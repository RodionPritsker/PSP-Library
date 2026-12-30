"""Replay emulator metadata changes on an isolated PSP memory stick."""
import argparse
import json
from pathlib import Path
import shutil
import struct
import tempfile
import time
from zipfile import ZipFile
import zlib

from test_ppsspp import launch, database


def run(root, out, harness, frog_log):
    stick = root / "memstick"
    app = stick / "PSP/GAME/PSPLIBRARY/EBOOT.PBP"
    release = app.read_bytes()
    media = stick / "testmedia"
    media.mkdir()
    dest = stick / "PSP/GAME/Gameboy Advance"
    (dest / "roms").mkdir(parents=True)
    (stick / "PSP/RETROARCH").mkdir()
    recent = stick / "PSP/RETROARCH/content_history.lpl"
    marker = dest / "lastPlayed"
    log = dest / "roms/froggba_debug.log"
    save = stick / "PSP/SAVEDATA/PSPLIBRARY"
    queue = save / "inbox"
    done = media / "finished"
    for i, name in enumerate(["Previous.gba", "Library Test.gba", "Comet.GBA", "Pulse.gb", "Amber.sfc",
                              "Quartz.gba", "Sol.gba"]):
        (dest / "roms" / name).write_bytes(bytes([i+1]) * 16400)
    base = "ms0:/PSP/GAME/Gameboy Advance/roms/"
    marker.write_text(base + "Previous.gba", encoding="utf-8")
    log.write_text("load_gamepak: Starting to load game: " + base + "Previous.gba\n", encoding="utf-8")
    recent.write_text('{"items":[{"path":"ms0:/old.gb"}]}', encoding="utf-8")
    shutil.copyfile(harness, app)
    for count, mode in enumerate(("frog", "retro", "late")):
        count *= 2
        if mode == "late":
            # Start with only lastPlayed, as on a Street without debug logs.
            log.unlink()
        flag = media / f"{mode}.flag"
        flag.touch()
        with launch(root, out, mode, "Tracker Test") as (_, press, command):
            assert len(list(queue.glob("*.run"))) == count, "Stale history started tracking"
            if mode == "frog":
                event = (frog_log.read_bytes() if frog_log else
                         ("load_gamepak: Starting to load game: " + base + "Library Test.gba\n").encode())
                with log.open("ab") as stream:
                    stream.write(event)
            elif mode == "late":
                marker.write_text(base + "Quartz.gba", encoding="utf-8")
            else:
                recent.write_text(json.dumps({"items": [{"path": base + "Pulse.gb"}]}), encoding="utf-8")
            for _ in range(8):
                time.sleep(1)
                if len(list(queue.glob("*.run"))) == count + 1:
                    break
            assert len(list(queue.glob("*.run"))) == count + 1, "No load event"
            if mode == "frog":
                marker.write_text(base + "Library Test.gba", encoding="utf-8")
            time.sleep(5 if mode == "frog" else 12)
            assert len(list(queue.glob("*.run"))) == count + 1
            if mode == "frog":
                marker.write_text(base + "Comet.GBA", encoding="utf-8")
                time.sleep(5)
                with log.open("ab") as stream:
                    stream.write(b"unrelated log update\n")
            elif mode == "late":
                log.write_text("load_gamepak: Starting to load game: " + base + "Sol.gba\n", encoding="utf-8")
            else:
                recent.write_text(json.dumps({"items": [{"path": base + "Amber.sfc"},
                                                         {"path": base + "Pulse.gb"}]}), encoding="utf-8")
            for _ in range(40):
                if done.is_file():
                    break
                time.sleep(1)
            assert done.is_file() and len(list(queue.glob("*.run"))) == count + 2
        done.unlink()
        flag.unlink()

    times = []
    for journal, platform in zip(sorted(queue.glob("*.run")), [3, 3, 4, 7, 3, 3]):
        data = journal.read_bytes()
        assert len(data) == 1024
        durations = []
        for slot in (data[:512], data[512:]):
            magic, start, duration, system = struct.unpack_from("<4I", slot)
            assert magic == 0x31524c50 and system == platform and start == int(journal.stem, 16)
            assert zlib.crc32(slot[:-4]) == struct.unpack_from("<I", slot, 508)[0]
            durations.append(duration)
        times.append(max(durations))
    print("ROM durations", times, flush=True)
    assert all(4 <= times[i] <= 15 for i in (0, 1, 3, 5)), times
    assert 19 <= times[2] <= 21, times  # switch on the next 10-second poll
    assert 29 <= times[4] <= 31, times  # absent log rediscovered on third slow poll

    app.write_bytes(release)
    app.parent.rename(stick / "PSP/PSPLIBRARY")
    (dest / "roms/Library Test.gba").unlink()
    user = save / "library.db"
    with launch(root, out, "moved", app="PSPLIBRARY/EBOOT.PBP") as (shot, press, command):
        shot("rom-grid")
        shot("rom-status", "triangle down down cross")
        shot("rom-statistics", "circle triangle down cross")
        data = database(user)
        assert b"GAMES 6\n" in data and b"SESSIONS 6\n" in data, data
        assert b"Previous" not in data and not list(queue.glob("*.run"))
        for title in [b"Library Test|GBA", b"Comet|GBA", b"Pulse|GB", b"Amber|SNES",
                      b"Quartz|GBA", b"Sol|GBA"]:
            assert title in data, data
        assert sum(int(x.split(b"|")[-1]) for x in data.splitlines() if x.startswith(b"S|")) == sum(times)
        (out / "rom-import.txt").write_bytes(user.read_bytes())
    print("ROM checks passed")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--frog-log", type=Path, help="FrogGBA test event for Library Test.gba")
    for key in ("ppsspp", "street_zip", "test_eboot", "output"):
        parser.add_argument(key, type=Path)
    args = parser.parse_args()
    output = args.output.resolve()
    output.mkdir(parents=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        root = Path(tmp)
        shutil.copy2(args.ppsspp / "PPSSPPWindows64.exe", root)
        shutil.copytree(args.ppsspp / "assets", root / "assets")
        with ZipFile(args.street_zip) as package:
            package.extractall(root / "memstick")
        run(root, output, args.test_eboot, args.frog_log)
