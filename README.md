# PSP Library v0.5

PSP Library is an offline game-activity diary for PSP and PPSSPP. It stores game metadata and sessions locally; it does not launch games, hook a system PRX, download covers, or provide online features.

The 480x272 PSP GU interface supports a 3x2 grid, a compact list, Latin and Cyrillic text, 14 color themes and local PNG covers. v0.5 adds a Statistics screen with platform filters and a top five by play time. Game Details shows the average duration and a four-row paged history, newest records first. The header shows the selected sort order.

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
src/tracker/         Existing PSP identity/session adapter
assets/fonts/        Generated Noto Sans SDF/T8 atlas and license notices
covers/              Original test covers used by the demo fixtures
tools/               Build-time atlas generator
tests/               Host-side core/storage/tracker tests
scripts/             PPSSPP ZIP packaging and Windows emulator checks
```

## Build

The reproducible PSP build uses the official PSPDEV toolchain:

```sh
mkdir build
cd build
psp-cmake ..
make -j2
```

This creates `build/EBOOT.PBP`. The root `Makefile` is also available for a direct PSPSDK build. The PSP target links the GU, PNG, and zlib libraries supplied by PSPDEV.

### Font atlas generation

The PSP runtime does not contain a font generator. The checked-in `assets/fonts/` files are the generated runtime resource. To regenerate them during development, provide a build-time `msdf-atlas-gen` executable and a licensed Noto Sans Medium source font:

```powershell
powershell -ExecutionPolicy Bypass -File .\tools\build_font_atlas.ps1 `
  -MsdfAtlasGen C:\path\to\msdf-atlas-gen.exe `
  -Font C:\path\to\NotoSans-Medium.ttf
```

The generator emits a grayscale SDF as an 8-bit T8 texture plus a compact lookup/metrics file. Runtime drawing uses the PSP GU T8 path and a 256-entry CLUT; it performs no per-glyph heap allocation. If either resource is missing, the UI remains safe and uses an outline fallback.

The GitHub Actions workflow runs host tests first, then builds the EBOOT in `pspdev/pspdev:latest`, packages the EBOOT, font atlas, cover resources, and the 100-game test-mode flag example, and uploads both artifacts.

## Installation and data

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

It contains the active theme in a readable format such as `version=1`, `theme=dark`, and `accent=amber`. The default is Dark Amber. Settings changes are previewed in memory and are written only after Apply; Cancel or Circle discards them. Missing, malformed, unknown, or unsupported configuration values safely return to Dark Amber.

The normal five-game demo is stored separately as `demo.db` and is never saved over user data. If the user database is missing, the app starts in demo mode.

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

**Statistics** opens on the current platform. Use L/R to browse platforms without changing the library selection. The bars show each game's play time relative to the longest one on that platform. Totals use stored game counters. The history pages show available records, which can be fewer than the stored session count in imported data. Totals use hours and minutes, with seconds for sub-minute values. History durations include seconds.

**Settings** previews Dark/Light and Amber/Ocean/Mint/Forest/Violet/Rose/Crimson. Change a value with Left/Right, L/R or X. Apply saves `config.ini`. Cancel, Circle and Triangle discard changes. Choose **Exit PSP Library** from the main menu to quit.

Selection is remembered independently for every platform filter, including when sorting, paging, or changing view modes.

## Covers

`pspl_game_t.cover_path` remains the source of truth and is stored in PSPLIB 2 without a format change. Relative paths are resolved below `ms0:/PSP/GAME/PSPLIBRARY/`; absolute `ms0:/` and `ef0:/` paths are also accepted.

Use non-interlaced PNG files up to 2048×2048. The decoder reads one row at a time and scales the image to fit 128×176. It loads at most one new path after each synchronized frame. Eight cache slots hold textures or failed lookups. Missing, invalid and unsupported files use a placeholder. Restart the application to retry a replaced file.

The included `covers/` files are original project test artwork, pre-scaled to fit the runtime's 128x176 decode limit. This keeps the first demo page fast on PSP; user-supplied larger PNGs are still streamed and reduced safely at runtime. No network downloading is performed.

## Rendering and memory

The two 512×272 RGBA framebuffers use 1,114,112 bytes of VRAM. A 16-bit depth buffer reserves 278,528 bytes. All three use separate byte ranges. The two GU command lists use 1 MiB each in RAM. The eight cover textures can use up to 1 MiB combined with power-of-two padding. The packaged T8 atlas is 262,144 bytes and its metadata is 138,780 bytes on disk. These figures describe resource sizes. Actual peak RAM usage on hardware has yet to be measured.

Typography uses proportional metrics, UTF-8 codepoint boundaries, Latin/Cyrillic fallback, word wrapping, and ellipsis. The theme module contains all 14 Dark/Light x Amber/Ocean/Mint/Forest/Violet/Rose/Crimson combinations with semantic colors. v0.5 applies the active palette live to GRID, LIST, GAME DETAILS, menus, settings, controls, and placeholders without reloading the font atlas or cover textures. LIST uses a compact geometric missing-cover icon so platform names are not clipped inside 23x23 thumbnails; GRID and GAME DETAILS retain their larger platform-labelled placeholders.

## Compatibility

The v0.5 changes preserve the following features.

- PSPLIB 2 and migration from legacy databases
- dynamic game/session storage, CRC validation, and `.bak` recovery
- filtering, sorting, selection memory, event handling, and tracker API
- the existing canonical PSP identity behavior
- the independent PSPLIB theme configuration (it never changes `library.db`, `demo.db`, `test100.db`, or PSPLIB 2)

The app remains an offline diary. Launching games, a real PRX tracker, achievements, online services, and richer analytics remain out of scope.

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
python scripts/test_ppsspp.py D:/PPSSPP release/v0.5/psp-library-ppsspp.zip build/ppsspp-check
```

The checks cover the demo, filters, sorting, session history, statistics, theme previews and restart, failed saves, TEST 100, a synthetic user database, backup recovery, broken covers and cache eviction. Review captures for legibility and clipping. Validate VRAM behavior, input response and memory stick timing separately on a physical PSP before describing a build as hardware-validated.
