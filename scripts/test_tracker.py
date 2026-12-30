"""Exercise the PSP recorder's file I/O and the shipping reader on temporary media.
The test-only EBOOT provides boot information in place of a CFW kernel."""
import argparse
from pathlib import Path
import shutil
import struct
import tempfile
import time
from zipfile import ZipFile
import zlib

from test_ppsspp import launch, database


def sfo(disc, title, category):
    entries, keys, data = bytearray(), bytearray(), bytearray()
    for key, value in (("DISC_ID", disc), ("TITLE", title), ("CATEGORY", category),
                       ("DISC_VERSION", "1.01")):
        field = value.encode() + b"\0"
        size = (len(field) + 3) & ~3
        entries.extend(struct.pack("<HHIII", len(keys), 0x0204, len(field), size, len(data)))
        keys.extend(key.encode() + b"\0")
        data.extend(field.ljust(size, b"\0"))
    while len(keys) % 4:
        keys.append(0)
    k = 20 + len(entries)
    return struct.pack("<4sIIII", b"\0PSF", 0x101, k, k + len(keys), 4) + entries + keys + data


def prepare(root):
    media = root / "memstick/testmedia"
    disc = media / "PSP_GAME"
    disc.mkdir(parents=True)
    (media / "fixture.flag").touch()
    art = root / "memstick/PSP/GAME/PSPLIBRARY/covers"
    (disc / "PARAM.SFO").write_bytes(sfo("ULUS12345", "Aster PSP Test", "UG"))
    shutil.copyfile(art / "aurora-quest.png", disc / "ICON0.PNG")
    ps1 = sfo("SLUS-01234", "Orbit PS1 Test", "ME")
    icon = (art / "neon-racers.png").read_bytes()
    start = 40 + len(ps1)
    pbp = struct.pack("<4s9I", b"\0PBP", 0x10000, 40, start, *([start + len(icon)] * 6))
    (media / "EBOOT.PBP").write_bytes(pbp + ps1 + icon)
    return media


def check(root, output, harness):
    game = root / "memstick/PSP/GAME/PSPLIBRARY"
    app = game / "EBOOT.PBP"
    release = app.read_bytes()
    media = prepare(root)
    save = root / "memstick/PSP/SAVEDATA/PSPLIBRARY"
    queue = save / "inbox"
    user = save / "library.db"
    shutil.copyfile(harness, app)
    with launch(root, output, "recorder", "Tracker Test"):
        first = None
        for _ in range(110):
            if (media / "finished").exists():
                break
            files = sorted(queue.glob("*.run"))
            if len(files) == 2 and files[1].stat().st_size == 512:
                first = struct.unpack_from("<I", files[1].read_bytes(), 8)[0]
            time.sleep(1)
        assert (media / "finished").exists(), "The recorder did not finish"
    app.write_bytes(release)
    assert not user.exists()
    journals = sorted(queue.glob("*.run"))
    assert len(journals) == 2, journals
    originals = {}
    for journal, platform in zip(journals, [1, 2]):
        raw = journal.read_bytes()
        originals[journal] = raw
        assert len(raw) == 1024
        times = []
        for slot in (raw[:512], raw[512:]):
            magic, start, seconds, system = struct.unpack_from("<4I", slot)
            assert magic == 0x31524c50 and system == platform and start == int(journal.stem, 16)
            assert zlib.crc32(slot[:-4]) == struct.unpack_from("<I", slot, 508)[0]
            times.append(seconds)
        print(journal.name, "checkpoint times", times, flush=True)
        if platform == 1:
            assert 12 <= times[0] <= 13 and 14 <= times[1] <= 16, times
        else:
            assert first is not None and 3 <= first <= 4, first
            assert 60 <= times[1] - first <= 62, times
            assert 68 <= times[0] <= 70, times  # clean stop between periodic saves
    for name, cover in [("PSP-ULUS-12345", "aurora-quest"), ("PS1-SLUS-01234", "neon-racers")]:
        assert (save / f"icons/{name}.png").read_bytes() == (game / f"covers/{cover}.png").read_bytes()
    # Removal of the source must not lose the icon, history or game.
    (media / "EBOOT.PBP").unlink()
    with launch(root, output, "import") as (shot, press, command):
        grid = shot("imported")
        shot("tracker-history", "triangle down cross left")
        assert user.exists(), "No library after import"
        data = database(user)
        assert b"GAMES 2\n" in data and b"SESSIONS 2\n" in data, data
        assert b"|PSP|PSP:ULUS-12345|1.01|" in data and b"|PS1|PS1:SLUS-01234|1.01|" in data
        assert b"icons/PSP-ULUS-12345.png" in data and b"icons/PS1-SLUS-01234.png" in data
        assert not list(queue.glob("*.run"))
        shot("psp-history", "circle cross")
        shot("ps1-history", "circle right cross")
        shot("tracker-totals", "triangle down cross")
        (output / "import.txt").write_bytes(user.read_bytes())

    for path, raw in originals.items():
        path.write_bytes(raw)
    with launch(root, output, "replay") as (shot, press, command):
        assert shot("replay") == grid
        assert database(user) == data and not list(queue.glob("*.run"))

    # Lose the newer slot during a simulated power cut on another launch.
    old = originals[journals[0]]
    start = int(journals[0].stem, 16) + 120
    slot = bytearray(old[:512])
    struct.pack_into("<II", slot, 4, start, 8)
    struct.pack_into("<I", slot, 508, zlib.crc32(slot[:-4]))
    torn = queue / f"{start:08X}.run"
    torn.write_bytes(slot + old[512:653])
    flag = save / "test100.flag"
    flag.touch()
    with launch(root, output, "isolated") as (shot, press, command):
        shot("isolated")
        assert database(user) == data and torn.exists() and (save / "test100.db").is_file()
    flag.unlink()
    blocked = save / "library.db.tmp"
    blocked.mkdir()
    with launch(root, output, "blocked") as (shot, press, command):
        shot("blocked")
        assert database(user) == data and torn.exists()
    blocked.rmdir()
    with launch(root, output, "retry") as (shot, press, command):
        shot("retry", "cross")
        assert not torn.exists() and b"SESSIONS 3\n" in database(user)
        assert database(user).splitlines()[-1].endswith(b"|8")
        assert database(save / "library.db.bak") == data
        recovered = database(user)

    # Repeat the last import from the good backup with a corrupt primary.
    # A separate, entirely broken journal must survive for diagnosis.
    user.write_bytes(b"damaged primary")
    torn.write_bytes(slot)
    broken = queue / f"{start+1:08X}.run"
    broken.write_bytes(bytes(1024))
    with launch(root, output, "backup") as (shot, press, command):
        shot("backup")
        assert database(user) == recovered and not torn.exists()
        assert broken.read_bytes() == bytes(1024)
        assert (save / "library.db.bad").read_bytes() == b"damaged primary"
        assert database(save / "library.db.bak") == data
    broken.unlink()
    (root / "memstick/seplugins/pspltracker.prx").unlink()
    with launch(root, output, "missing-plugin") as (shot, press, command):
        notice = shot("missing-plugin")
        normal = shot("dismissed", "square")
        assert notice != normal and notice[:480*247*3] == normal[:480*247*3]
        assert database(user) == recovered
    print("Capture harness and PSP Library import checks passed")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("ppsspp", "street_zip", "test_eboot", "output"):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    output = args.output.resolve()
    output.mkdir(parents=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        root = Path(tmp)
        shutil.copy2(args.ppsspp / "PPSSPPWindows64.exe", root)
        shutil.copytree(args.ppsspp / "assets", root / "assets")
        with ZipFile(args.street_zip) as package:
            package.extractall(root / "memstick")
        check(root, output, args.test_eboot)


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O")
    main()
