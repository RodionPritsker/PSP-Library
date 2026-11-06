# PSP Library v0.3.2

PSP Library is an offline game-activity diary for PSP and PPSSPP. It stores game metadata and sessions locally; it does not launch games, hook a system PRX, download covers, or provide online features.

The v0.3.2 UI is designed for the 480x272 PSP screen and uses the PSP GU for rendering. It adds readable Latin/Cyrillic typography, 14 user-selectable Dark/Light themes, a compact 3x2 grid, a title-prioritized list mode, graphical game details, local PNG covers, a bounded image cache, and the existing PSPLIB 2 database/core APIs.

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
scripts/             PPSSPP ZIP packaging helper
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

Copy the generated EBOOT to:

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
- Circle: return from details
- SELECT: switch grid/list mode
- START: cycle title, total-time, and recently-played sorting
- L/R: switch platform filter
- Square: create a short test session for the selected game
- Triangle: open the main menu

The main menu keeps the current library state visible and offers Settings and Exit PSP Library. Settings provides independent Dark/Light and Amber/Ocean/Mint/Forest/Violet/Rose/Crimson choices, with color swatches and immediate preview. Apply writes `config.ini`; Cancel or Circle restores the previously active theme without changing the game selection, filter, sorting, page, or view mode.

Selection is remembered independently for every platform filter, including when sorting, paging, or changing view modes.

## Covers

`pspl_game_t.cover_path` remains the source of truth and is stored in PSPLIB 2 without a format change. Relative paths are resolved below `ms0:/PSP/GAME/PSPLIBRARY/`; absolute `ms0:/` and `ef0:/` paths are also accepted.

PNG files are decoded only when first needed. The decoder streams source rows and scales into a maximum 128x176 RGBA texture, so large source images do not require a full-size decoded bitmap. Decoding happens between synchronized GU frames, one uncached path per loop, so a large cover cannot block or corrupt a partially submitted frame during startup or navigation. Eight cache slots are used with oldest-unused replacement; entries referenced by the current GU frame are pinned until that frame has been synchronized. Missing, corrupt, unsupported, or absent files draw a platform-colored placeholder and never terminate the app. Covers are used in the grid, list, and detail screen and survive EBOOT/database updates because they are independent files.

The included `covers/` files are original project test artwork, pre-scaled to fit the runtime's 128x176 decode limit. This keeps the first demo page fast on PSP; user-supplied larger PNGs are still streamed and reduced safely at runtime. No network downloading is performed.

## Rendering and memory

The UI no longer uses `pspDebugScreenPrintf`. It uses a compact PSP GU layer with two 512x272 RGBA framebuffers, VBlank synchronization, a depth-buffer reservation, alpha blending, textured sprites, geometric panels, and a generated SDF/T8 font. The framebuffer pair uses about 1.1 MiB of VRAM; the depth buffer reserves about 0.28 MiB. Cover textures are kept in regular RAM, with eight scaled textures requiring at most roughly 720 KiB plus decoder working memory for one PNG row. GU command lists are 1 MiB each, vertices are allocated from the active list, and texture buffers are 16-byte aligned before cache writeback. The new font package is 262,144 bytes of T8 pixels plus 137,212 bytes of metrics/lookup data before allocator overhead; these are resource sizes, not PSP heap measurements. The implementation keeps the existing framebuffer/command-list lifetimes and avoids transitions and full-library cover preloading.

Typography uses proportional metrics, UTF-8 codepoint boundaries, Latin/Cyrillic fallback, word wrapping, and ellipsis. The theme module contains all 14 Dark/Light x Amber/Ocean/Mint/Forest/Violet/Rose/Crimson combinations with semantic colors. v0.3.2 applies the active palette live to GRID, LIST, GAME DETAILS, menus, settings, controls, and placeholders without reloading the font atlas or cover textures. LIST uses a compact geometric missing-cover icon so platform names are not clipped inside 23x23 thumbnails; GRID and GAME DETAILS retain their larger platform-labelled placeholders.

## Compatibility

The v0.3.2 changes preserve:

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

This workspace does not contain a PSPDEV compiler, PPSSPP runtime, or physical PSP, so those runtime checks must be completed from the GitHub Actions artifacts. In particular, verify PNG rendering, VRAM behavior, input feel, and the exact package layout in PPSSPP or on a PSP Street E1000 before treating the release as hardware-validated.
