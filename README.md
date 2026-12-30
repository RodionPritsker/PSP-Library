# PSP Library v1.5

An offline activity diary for the PSP Street E1000 running 6.60 PRO-C + Infinity 2. Version 1.5 adds offline activity statistics and a three-item menu. The XMB launcher and recorder are unchanged from 1.4.2.

The 480x272 PSP GU interface supports a 3x2 grid, a compact list, Latin and Cyrillic text, 14 color themes and local PNG covers. Statistics includes a top five, charts, a calendar, personal records and a shared session history. See the [480×272 design review](docs/Design-v1.5.md). Game Details shows the average duration and a four-row paged history, newest records first. The header shows the selected sort order.

## Project structure

```text
include/psplibrary/
  core.h             Game model, filtering, sorting, and events
  storage.h          PSPLIB 2 database format and backup recovery
  navigation.h       Selection memory per platform filter
  demo.h             Five-game and isolated 100-game fixtures
  gfx.h              PSP GU 2D primitives and framebuffer setup
  text.h             SDF/T8 text renderer, metrics, wrapping, and clipping
  text_layout.h      Portable UTF-8 boundary helpers
  theme.h            14 semantic Dark/Light x accent themes
  theme_config.h     Safe config.ini load/save for the active theme
  image.h            PNG cover cache API
  ui.h               PSP screens and controller navigation
src/core/            Portable library, storage, navigation, fixtures, themes, and UTF-8 helpers
src/psp/
  gfx.c              GU initialization, double buffering, primitives
  text.c             Offline SDF/T8 atlas renderer with CLUT and fallback
  image.c            Streaming PNG decode, resize, cache, and fallback
  ui.c               Grid, list, details, input repeat, and navigation
  inbox.c            Read, validate, commit and acknowledge queued sessions
src/tracker/         PSP identity, SFO/PBP parsing, checkpoints and import
plugin/              GAME and POPS kernel PRX, install guide and config examples
assets/fonts/        Generated Noto Sans SDF/T8 atlas and license notices
covers/              Original test covers used by the demo fixtures
tools/               Build-time atlas generator
xmb/                 Optional independent GPLv3+ XMB launcher and source notices
tests/               Host-side core/storage/tracker tests
tests/capture/       Test-only user-mode recorder with synthetic media
scripts/             PPSSPP ZIP packaging and Windows emulator checks
```

## Build

The reproducible PSP build uses the official PSPDEV toolchain:

```sh
make -C plugin all
make -C xmb all
mkdir -p build/capture
cd build
psp-cmake ..
make -j2
cd capture
psp-cmake ../../tests/capture
make -j2
```

This creates `plugin/pspltracker.prx`, `xmb/psplxmb.prx`, `build/EBOOT.PBP` and a test-only `build/capture/EBOOT.PBP`. The root `Makefile` is also available for a direct PSPSDK build. The PSP target links the GU, PNG, and zlib libraries supplied by PSPDEV.

### Font atlas generation

The PSP runtime does not contain a font generator. The checked-in `assets/fonts/` files are the generated runtime resource. To regenerate them during development, provide a build-time `msdf-atlas-gen` executable and a licensed Noto Sans Medium source font:

```powershell
powershell -ExecutionPolicy Bypass -File .\tools\build_font_atlas.ps1 `
  -MsdfAtlasGen C:\path\to\msdf-atlas-gen.exe `
  -Font C:\path\to\NotoSans-Medium.ttf
```

The generator emits a grayscale SDF as an 8-bit T8 texture plus a compact lookup/metrics file. Runtime drawing uses the PSP GU T8 path and a 256-entry CLUT; it performs no per-glyph heap allocation. If either resource is missing, the UI remains safe and uses an outline fallback.

GitHub Actions runs the host tests, builds all four binaries in `pspdev/pspdev:latest`, checks for unresolved PRX symbols and packages the app with its fonts, covers and test-mode flag example. The recorder test binary stays outside the installation ZIPs.

## Installation and data

### PSP Street

**Upgrading from v1.4.2** — Replace only the existing `EBOOT.PBP`. The plugin configuration, save data and both PRXs can stay in place.

**Upgrading from v1.4 or v1.4.1** — Back up and replace `seplugins/pspltracker.prx` and the existing `EBOOT.PBP` in `PSP/GAME/PSPLIBRARY` or `PSP/PSPLIBRARY` if moved. Keep the existing XMB module, configuration and saved data. Exit the game before updating.

Use **psp-library-street-6.60.zip**. Read the [Russian installation and rollback guide](plugin/INSTALL-RU.txt). Back up `seplugins`, `PSP/GAME/PSPLIBRARY` and `PSP/SAVEDATA/PSPLIBRARY` first. Merge the ZIP with the card root. No active plugin lists or databases are included.

- On Windows, run `Setup-PSPLibrary.ps1` from the extracted card root. Option 1 backs up plugin lists, enables recording and requests a shortcut immediately before Memory Stick. It keeps the standard launcher as a fallback. Check for the shortcut after a full restart. Only after a successful launch, option 3 moves the app outside the games list. Option 2 restores the regular launcher and disables the shortcut. Use 2 before upgrading a moved installation or changing themes or plugins.
- The installer accepts CXMB themes containing only supported visual resources (RCO, gameboot.pmf and numbered BMP backgrounds) and the [XMB Item Hider 1.8 release](https://github.com/wad11656/XMB-Item-Hider-PSP/tree/v1.8) last before PSP Library. It checks the theme directory and plugin version, leaves third-party configuration untouched and falls back to Memory Stick on unsupported combinations. The 6.60 launcher wraps the Game storage call after the existing handlers, so both items are remapped by the same handler. Other categories are left alone. No flash writes. This is a hardware test build.
- On Street the add-on uses the unused LocationFree keys ET/FC/FL. With compatible 6.60 PAF exports it provides the artwork during named GIM decoding. It can also recognize the three previously inspected PS5 theme images by size and CRC when the atlas is loaded ahead of time. Other paths may retain the theme's icons. No flash or theme writes. To skip the icon integration create an empty seplugins/psplxmb-theme.flag and reboot. The alternative seplugins/psplxmb-folder.flag selects EK/EO/ES. Both leave the return fix active.
- For manual tracking alone add `ms0:/seplugins/pspltracker.prx 1` in GAME.TXT and POPS.TXT. To recover if XMB cannot boot, power off and use a card reader to select option 2. The ZIP includes the GPL source and notices for the launcher derived from [Game Categories Lite](https://github.com/codestation/gclite).

Remove `test100.flag`, play a supported game for a minute, return to XMB and open PSP Library. Look for its session in Statistics → History. The footer shows import problems, backup recovery or a missing recorder when the XMB module or CFW plugin lists are present until the first button press.

The plugin reads DISC_ID, TITLE and DISC_VERSION from PARAM.SFO on the mounted game disc or in a PBP, and caches ICON0.PNG in `PSP/SAVEDATA/PSPLIBRARY/icons`. A valid disc ID is required. The recorder initially waits about 12 seconds for discs or 3 seconds for PBPs. Short launches may be missed. PSP and PS1 time samples normally occur every two seconds. Sampling gaps over three seconds, including long suspends, are excluded. Pauses inside a game still count. A journal in `inbox` alternates between two 512-byte CRC-protected records every 60 seconds of play after the first save. A clean stop also tries to save the tail. Forced exits can lose the last interval, and storage failures may lose more.

The app reads up to 128 journals per normal launch, ignores invalid records, and verifies the saved database before clearing imported files. Reopening after an interrupted import skips sessions with the same game, start and duration. Preserve the whole save directory if import fails. TEST 100 leaves the queue alone. Removing the original game leaves its history and cached image intact.

### ROM detection

The Street ZIP no longer installs the Windows ROM sync scripts. Removing both Sync-ROMs files from the card does not affect recording or previously cached artwork.

The app applies `PSP/SAVEDATA/PSPLIBRARY/roms.tsv` (tracker key, tab, UTF-8 title) and `icons/PLATFORM-Rxxxxxxxx.png` at startup. Existing cover files are preserved. Cached titles and images work offline, survive ROM renames, and do not rewrite play history.

The GAME recorder takes an initial snapshot and polls only the selected emulator's metadata every five seconds while waiting for a ROM and during its first ten seconds of play, then every ten seconds. With lastPlayed present, missing optional FrogGBA logs are rechecked every third steady poll. Rapid switches between polls can be missed or attributed to the previous ROM. It recognizes FrogGBA by its directory (Gameboy Advance or FrogGBA) or FROGGBA.CFG and reads lastPlayed plus new load lines from froggba_debug.log in the emulator or roms directory. For RetroArch in PSP/GAME/RetroArch or a *_libretro.PBP core, enable uncompressed history at `ms0:/PSP/RETROARCH/content_history.lpl`. The first entry must contain a plain absolute ms0 path in the first 4 KiB. Supported raw files are .gba, .gb, .gbc, .nes, .sfc and .smc. ZIP members, compressed playlists and arbitrary other emulators are outside this scope.

Time starts on a new observable load event for an accessible ROM. Returning to the emulator menu may continue the timer until a switch or exit. A failed boot after a signal can count, and a repeated load without metadata changes can be missed. ROM keys use the platform and a CRC32 sample of the size and up to 8 KiB from both ends combined. Renames can keep history. Revisions with matching samples can collide. No user ROMs, emulator binaries or BIOS files are distributed.

### App only and PPSSPP

Use **psp-library-ppsspp.zip**. [PPSSPP's plugin system](https://www.ppsspp.org/docs/reference/plugins/) cannot load traditional CFW plugins.

For a full installation, merge the ZIP’s `PSP` directory into the memory stick root. Keep the existing SAVEDATA folder. The executable and its sibling `assets` and `covers` folders belong under PSPLIBRARY. The executable path is

```text
ms0:/PSP/GAME/PSPLIBRARY/EBOOT.PBP
```

The user database is stored at:

```text
ms0:/PSP/SAVEDATA/PSPLIBRARY/library.db
```

The independent interface configuration is stored at:

```text
ms0:/PSP/SAVEDATA/PSPLIBRARY/config.ini
```

The original three-line file remains valid. The app starts in Russian on a PSP configured for Russian and in English otherwise. In **Triangle → Settings → Language**, select English or Русский with Left/Right, then choose Apply. Changes appear immediately. Cancel, Circle and Triangle restore the previous language and theme. Saving appends a fourth line, `language=en` or `language=ru`, to the version, theme and accent settings. This choice takes precedence over the console setting. Remove the language line before downgrading to v1.0 if you want to keep your theme. Game titles are unchanged. Invalid files use Dark Amber and the system language.

The five-game demo uses a separate `demo.db` when there is no user library or importable session. It never writes over the user database.

### 100-game UI test mode

The 100-game fixture is isolated from `library.db`. Create an empty file at:

```text
ms0:/PSP/SAVEDATA/PSPLIBRARY/test100.flag
```

The packaged `PSP/SAVEDATA/PSPLIBRARY/test100.flag.example` can be renamed to `test100.flag`. On the next launch, the app creates/loads `test100.db` with 100 deterministic games across PSP, PS1, GBA, GB, GBC, NES, SNES, and OTHER. Remove the flag to return to normal mode; the test database is left untouched.

## Controls

- D-pad: move selection; holding a direction repeats movement
- X: open the selected game
- Circle: return from details or close a menu
- Left/Right in details: page through the session history
- SELECT: switch grid/list mode
- START: cycle title, total-time, and recently-played sorting
- L/R: switch platform filter
- Square: add 45 seconds in DEMO or TEST 100. Only the corresponding fixture database is written. Square has no effect in MY LIBRARY.
- Triangle: open the main menu from the library or a game, or dismiss the active menu

**Statistics** uses Left/Right for Overview, Chart, Calendar, Records and History. Square cycles all time, last seven days including today, current month, current year and today. L/R controls the independent platform filter. Up/Down browses calendar months or history pages. The calendar always displays a full month. The all-time overview retains legacy game totals. Other views use available sessions, counted on their local start date. Today groups starts by hour. The all-time chart uses months for a single year or groups of years for longer histories. Records include the longest session, busiest day and longest streak with its date range.

**Settings** previews English/Russian, Dark/Light and Amber/Ocean/Mint/Forest/Violet/Rose/Crimson. Change a value with Left/Right, L/R or X. Apply saves `config.ini`. Cancel, Circle and Triangle discard changes. Choose **Exit PSP Library** from the main menu to quit.

Selection is remembered independently for each platform within a session. START, SELECT and the shoulder buttons persist sort order, grid/list layout and separate library/statistics filters in `PSP/SAVEDATA/PSPLIBRARY/view.ini`. TEST 100 leaves these choices alone. The app reads the file before the first sort. Removing it restores the initial grid, title sorting and all platforms.

## Covers

`pspl_game_t.cover_path` remains the source of truth and is stored in PSPLIB 2 without a format change. Relative paths are resolved from the EBOOT directory. Absolute `ms0:/` and `ef0:/` paths are also accepted.

Use standard or Adam7-interlaced PNG files up to 2048×2048. The decoder reads one row at a time and scales the image to fit 128×176. It loads at most one new path after each synchronized frame. Eight cache slots hold textures or failed lookups. Missing, invalid and unsupported files use a landscape placeholder. Restart the application to retry a replaced file.

The included `covers/` files are original project test artwork, pre-scaled to fit the runtime's 128x176 decode limit. This keeps the first demo page fast on PSP; user-supplied larger PNGs are still streamed and reduced safely at runtime. No network downloading is performed.

## Rendering and memory

The two 512×272 RGBA framebuffers use 1,114,112 bytes of VRAM. A 16-bit depth buffer reserves 278,528 bytes. All three use separate byte ranges. The two GU command lists use 1 MiB each in RAM. The eight cover textures can use up to 1 MiB combined with power-of-two padding. The packaged T8 atlas is 262,144 bytes and its metadata is 138,780 bytes on disk. These figures describe resource sizes. Actual peak RAM usage on hardware has yet to be measured.

Typography uses proportional metrics, UTF-8 codepoint boundaries, Latin/Cyrillic fallback, word wrapping, and ellipsis. The theme module contains all 14 Dark/Light x Amber/Ocean/Mint/Forest/Violet/Rose/Crimson combinations with semantic colors. The app applies the active palette live to GRID, LIST, GAME DETAILS, menus, settings, controls, and placeholders without reloading the font atlas or cover textures. Missing covers use small platform illustrations. The grid adapts to landscape and portrait artwork and preserves aspect ratios. The list uses a compact cartridge icon. Game details give the title the full top row and keep four history entries visible.

## Compatibility

v1.5 preserves the following features.

- PSPLIB 2 and migration from legacy databases
- dynamic game/session storage, CRC validation, and `.bak` recovery
- filtering, sorting, selection memory, event handling, and tracker API
- the existing canonical PSP identity behavior
- the independent PSPLIB theme configuration (it never changes `library.db`, `demo.db`, `test100.db`, or PSPLIB 2)

Launching games, achievements and online services remain out of scope.

## Tests and verification

Host tests can be run with any C99 compiler:

```sh
cd tests
make clean
make CFLAGS="-std=c99 -Wall -Wextra -Werror -pedantic -O2 -I../include"
make run
```

The test suite covers deterministic IDs, navigation memory, event/session accounting, PSPLIB 2 round trips, escaping, corrupted/incomplete files, backup recovery, missing-file persistence, tracker identity, and scaling to 1000 games/10000 sessions. The CI workflow additionally checks the PSPDEV build and verifies that `EBOOT.PBP` is produced.

### PPSSPP smoke test on Windows

Run with a trusted package, a desktop session and PPSSPP for Windows (tested with 1.20.4). Give each run a new output directory. The script copies the executable and assets to a temporary directory, creates an isolated memory stick, and uses the emulator's debugger for controller input. It saves 480×272 window captures and logs in the output directory. Keep the emulator window unminimized and leave its controls idle.

```powershell
python -m pip install websocket-client Pillow
python scripts/test_language.py D:/PPSSPP release/v1.5/psp-library-street-6.60.zip build/language-check
python scripts/test_ppsspp.py D:/PPSSPP release/v1.5/psp-library-ppsspp.zip build/ppsspp-check
python scripts/test_tracker.py D:/PPSSPP release/v1.5/psp-library-street-6.60.zip build/capture/EBOOT.PBP build/recorder-check
python scripts/test_rom.py D:/PPSSPP release/v1.5/psp-library-street-6.60.zip build/capture/EBOOT.PBP build/rom-check
./scripts/test_setup.ps1 -Zip release/v1.5/psp-library-street-6.60.zip
```

The ROM test replays emulator file events and boots the moved EBOOT. The setup test exercises conflict detection, backups, repeated installation and rollback on a disposable directory. The recorder test runs the shared recorder code against synthetic disc and PBP data, then restores the shipping app and checks import, icon retention, replay, TEST 100 isolation, failed saves, torn journals and backup recovery. The test bypasses kernel startup. Verify PRX loading, real media, sleep/resume, HOME exit, and game compatibility separately on hardware.

The checks cover the demo, filters, sorting, session history, statistics, theme previews and restart, failed saves, TEST 100, a synthetic user database, backup recovery, broken covers and cache eviction. Review captures for legibility and clipping. Validate VRAM behavior, input response and memory stick timing separately on a physical PSP before describing a build as hardware-validated.
