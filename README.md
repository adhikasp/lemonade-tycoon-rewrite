# Lemonade Tycoon — native rewrite

A from-scratch, native C++26-preview + SDL3 reimplementation of **Lemonade Tycoon** (2002, Hexacto / Jamdat, PC v1.1.4), built by reverse-engineering the original game as a reference.

This is a **private** repo: the sprites in `assets/sprites/` are extracted from the original game for reference and must not be redistributed.

![Title — 4K capture](shots/4k/01_title.png)

## Build & run

Dependencies (Linux): CMake 3.25+ (with compiler dialect support), a recent C++ compiler and standard library, SDL3 3.4+, libpng, and zlib. GCC 16 with libstdc++ is the reference C++26-preview toolchain. C++23 is the published ISO standard; C++26 is still a draft.

See [C++ modernization notes](docs/CXX_MODERNIZATION.md) for the verified toolchain, architecture, and before/after checks.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/lemonade-tycoon-native            # play (runs from the repo root, finds ./assets)
```

If your compiler/library has C++23 but not C++26 preview support, configure a separate build:

```bash
cmake -S . -B build/cxx23 -DLT_CXX_STANDARD=23
cmake --build build/cxx23 -j
ctest --test-dir build/cxx23 --output-on-failure
```

For logic tests without SDL, fonts, or the game assets, configure with
`-DLT_BUILD_GAME=OFF` (zlib is still needed for the replay decoder).
The CTest suite covers deterministic game rules, the version-1 save codec against a C++17 fixture,
malformed saves and replay frames, and a full headless SDL campaign when the game target is enabled.
C++26 uses checked `std::span::at` in the decoder when the standard library provides it; C++23 uses the
same record-boundary validation. C++23 `std::expected`, range chunking and enumeration make format errors
and table traversal explicit without changing game rules.

The binary looks for assets in `$LT_ASSETS`, `./assets`, or next to the executable (`build/assets` is symlinked to the repo's `assets/`). Assets can be the original 640×480 set or a remastered set with a `scale.txt` (2× or 6×); the renderer reads the scale automatically. Saves go to `$XDG_DATA_HOME/lemonade-tycoon-native/slot{1,2,3}.sav` (override the directory with `LT_DATA_DIR`).

### Reproducible remaster assets

`assets/remaster/` holds editable, reproducible sources for everything the game draws: 78 vector SVGs for the sprites, the four original pixel fonts as standard BDF, the Liberation Sans TTFs, and the full 1,639-frame day animation as a lossless APNG plus exact millisecond timeline. Rebuild a runnable assets directory and verify it is pixel-identical to the baseline:

```bash
uv run tools/remaster/build_assets.py    # -> build/remaster_assets/
uv run tools/remaster/verify.py          # 0 differing pixels / metrics / timing
LT_ASSETS=build/remaster_assets ./build/lemonade-tycoon-native
```

See [assets/remaster/README.md](assets/remaster/README.md) for the format details, source regeneration and the upscaling workflow.

### High-DPI / 4K-width upscaled assets

Deterministic xBR pixel-art upscales of all 78 sprites (no AI hallucination and no network calls; text stays crisp, magenta-keyed sprites keep RGBA edges):

```bash
uv run tools/remaster/upscale.py --scale 2   # -> assets/upscale_2x (1280x960)
uv run tools/remaster/upscale.py --scale 6   # -> assets/upscale_6x (3840x2880)
LT_ASSETS=assets/upscale_6x ./build/lemonade-tycoon-native
```

The renderer reads `scale.txt` from the asset dir and renders at that multiple of the 640×480 logical canvas. 6× is two deterministic xBR passes (`xbr=n=3` then `xbr=n=2`) with the same RGBA key-decontamination pass. On a 16:9 4K display the 3840×2880 4:3 canvas runs fullscreen letterboxed at 2880×2160 with centred side bars; headless `--playtest` and `--movie` capture the full 3840×2880 canvas. The 2× and 6× rebuilds are byte-reproducible and the 1× renderer output is unchanged.

### Scripted playtest

```bash
LT_DATA_DIR=/tmp/lt-data ./build/lemonade-tycoon-native --playtest /tmp/lt-shots
```

Drives the same handlers the UI uses: creates a career, shops, visits every tab, captures the day animation at start/mid/end, runs a 30-day campaign, round-trips a save, then forces a bankruptcy. It writes 27 BMP screenshots and a ledger of every day to stdout (at the selected asset scale: 640×480 at 1×, 1280×960 at 2×, 3840×2880 at 6×). The last run is saved in `docs/playtest-log.txt`; 1× screenshots are in `shots/`, 4K captures in `shots/4k/`.

### Headless gameplay movie

```bash
LT_DATA_DIR=/tmp/lt-data ./build/lemonade-tycoon-native --movie /tmp/lt-movie
ffmpeg -y -framerate 30 -i /tmp/lt-movie/f_%05d.bmp -c:v libx264 -crf 20 -pix_fmt yuv420p -movflags +faststart playtest-10s.mp4
```

Runs a scripted 10-second tour — original title menu (1.0 s) → original Supplies screen (1.2 s) → full Day 2 animation fast-forwarded ~13× (6.0 s) → original Yesterday's Results screen (1.8 s) — and writes 300 640×480 BMP frames at 30 fps (10.0 s). With `LT_ASSETS=assets/upscale_6x` the same mode captures 3840×2880 frames. Encoded result: [playtest-10s.mp4](shots/playtest-10s.mp4); sampled frames: [playtest-storyboard.png](shots/playtest-storyboard.png).

![Playtest storyboard](shots/playtest-storyboard.png)

## Controls

| Input | Action |
|---|---|
| Mouse | Everything (tabs, buttons, cards, sliders) |
| `F1`–`F7` | Supplies, Recipe, Upgrades, Staff, Location, Stats, Menu |
| `Space` / `Enter` | Start day (in game) · skip day animation · next day (results) |
| `S` | Quick-save to current slot |
| `Esc` | Main screen → Menu tab · other screens → back |

In the company-name box, type with the keyboard (`Backspace`, `Enter` to confirm, max 20 characters).

## What's in the game

- **Resolution-independent SDL2 renderer**: 640×480 logical canvas, exact original 1× layout, plus 2× (1280×960) and 6× (3840×2880) remastered modes selected from `scale.txt`; fullscreen 4:3 letterboxing on 16:9 4K displays. The 1× output is verified pixel-identical to the rebuilt baseline.
- **Title → 3 save slots → name entry → main screen** with 7 tabs.
- **Supplies**: 4 ingredients (lemons, sugar, ice, cups), 3 pack sizes each, original pack sizes/prices and stock caps (96 / 96 / 500 / 200).
- **Recipe**: lemons, sugar and ice per pitcher (0–10 each), live cost per cup, taste rating against today's temperature, price per cup in $0.25 steps ($0.25–$5.00), customer/revenue forecast.
- **Upgrades**: all 13 original items with original names and prices ($49.99 → $9,999.99), each with a gameplay effect.
- **Staff**: Martine the Cashier ($60/day) and Simon The Lemon ($80/day).
- **Location**: all 10 original spots with original rents ($0 → $150/day) and traffic multipliers; lock when you can't cover the first day's rent. Marketing tiers: None / Flyers $10 / Banner $25 / Radio $50.
- **Stats**: scene art, company stats, 7-day weather + tomorrow's forecast, daily-profit bar chart.
- **Day simulation**: weather/temperature random walk (10–40 °C), customer demand from location traffic, weather, temperature, price, satisfaction, taste, upgrades, staff and marketing; missed sales (service rate); stock consumption; leftover ice melts overnight; rent, wages, marketing; earnings; satisfaction/popularity update.
- **Day animation**: scene, moving customers, clock 9:00 → 17:00 and running totals; skippable.
- **Results** screen with full breakdown and "NEW PROFIT RECORD!" banner; **bankruptcy** screen when cash goes below zero.
- **Save/load**: three text-format slots (company, day, cash, inventory, recipe, price, upgrades, staff, marketing, weather, 60-day history, RNG state).

## Screens

All screenshots below are 3840×2880 captures from the 6× (`assets/upscale_6x`) run; 1× captures of all 27 playtest screens are in [`shots/`](shots/).

| | |
|---|---|
| ![Supplies](shots/4k/02_main_supplies.png) | ![Recipe](shots/4k/04_recipe.png) |
| ![Upgrades](shots/4k/05_upgrades.png) | ![Staff](shots/4k/06_staff.png) |
| ![Location](shots/4k/07_location.png) | ![Stats](shots/4k/08_stats.png) |
| ![Day running](shots/4k/10_day_running.png) | ![Day 1 results](shots/4k/13_day1_results.png) |
| ![Bankrupt](shots/4k/26_bankrupt.png) | ![Late game stats](shots/4k/20_day22_stats.png) |

## Playtest summary

Scripted campaign, seed `20261218`, 30 days (full ledger in `docs/playtest-log.txt`):

- Day 1 (Suburbs, $1.00/cup, 4/2/2 recipe): 15 customers, 13 cups sold, $13.00 revenue, $1.79 stock used, $3.72 lost to melting (248 cubes), earnings **$7.49**, satisfaction 80% → matches the original's day-1 shape (12 cups, revenue $12, stock used ~$3.3, melted ice $2.64, earnings $6.04).
- Bot shops by need, picks the location by forecast, buys upgrades/staff once cushioned → cash 21.69 → 110.16 by day 31 with the High Output Citrus Juicer owned, best day $30.58 (day 13, hot day, Downtown: 71 cups).
- Save/load round-trip: identical company/day/cash/inventory.
- Forced bankruptcy path: cash −$9.99 on day 2 → bankruptcy screen reached.
- An early lesson the bot taught itself: on day 21 it rented Old Square ($100) on a cloudy day, hit the 200-cup stock cap at 110 sold (59 missed) and lost $7.95. The cap binds, as in the original.

## Repo layout

```
src/data.h      game data tables (supplies, upgrades, staff, locations, marketing)
src/game.*      deterministic state and day simulation, independent of SDL
src/save.*      version-1 save serialization, validation and slot metadata
src/replay.*    bounded RGB animation decode and seeking, independent of SDL
src/main.cpp    SDL3 shell, graphics assets, input, playtest/movie drivers
src/original_ui.inc  original-look scene layouts
tests/         CTest rules/codec cases and SDL campaign regression
assets/sprites  original sprites extracted from Lemonade.RB (magenta = transparent)
assets/fonts    Liberation Sans (OFL) for UI text
assets/remaster editable SVG/BDF/APNG source assets + manifest
assets/upscale_2x  deterministic xBR 2× sprites + fonts (1280x960)
assets/upscale_6x  deterministic xBR 6× sprites + fonts (3840x2880, 4K width)
assets/day_replay.bin  captured original day animation reference
docs/           reverse-engineering notes, rules & calibration, playtest log
shots/          1× playtest screenshots (27), movie, storyboard
shots/4k/       3840x2880 high-resolution README captures
tools/remaster/ export_sources.py, build_assets.py, verify.py, upscale.py
tools_extract_rb.py  extractor for the original Lemonade.RB archive
```

See [docs/REVERSE_ENGINEERING.md](docs/REVERSE_ENGINEERING.md) for how the original was taken apart, and [docs/GAME_RULES.md](docs/GAME_RULES.md) for the implemented formulas and their calibration against the original.

## Not done / known limits

- No sound (the original uses FMOD; the rewrite is silent).
- The day animation replays the original 640×480 capture (filtered-scaled at 2×/6×); static sprites use xBR and the original bitmap fonts retain their pixel look.
- Weather trends/month-end (day % 30), loans, and the original's full event/tip set are not reproduced.
- Some rules are calibrated approximations (documented in `docs/GAME_RULES.md`), not a bit-faithful port of the original assembly.
- Sprites are reused from the extracted original art; no original executable code is used.
