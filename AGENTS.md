# Engineering guide

## Build and verification

Linux reference build: GCC 16/libstdc++ in C++26-preview mode, SDL 3.4.22, libpng
1.6.59, zlib 1.4, and JsonCpp. C++23 is the supported fallback via
`-DLT_CXX_STANDARD=23`. Use recent CMake (3.25+ with compiler dialect support).
The app uses native SDL3. Linux is the tested platform; local MCP uses Linux
Unix-domain sockets and peer credentials.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

Python 3 enables the live MCP integration test. Use `-DLT_BUILD_GAME=OFF`
for SDL-free simulation, save and replay tests (zlib is still needed).
Test GUI or agent actions with disposable saves:
`LT_DATA_DIR=/path/to/test/saves`. Never use existing player slots for tests.

```sh
SDL_VIDEODRIVER=dummy LT_DATA_DIR=/tmp/lt-test-saves \
  ./build/lemonade-tycoon-native --playtest /tmp/lt-test-shots
LT_DATA_DIR=/tmp/lt-movie-saves ./build/lemonade-tycoon-native --movie /tmp/lt-movie
ffmpeg -framerate 30 -i /tmp/lt-movie/f_%05d.bmp -c:v libx264 -crf 20 -pix_fmt yuv420p playtest.mp4
```

The scripted baseline covers the 30-day ledger, all tabs, save/load and
bankruptcy (27 BMPs); the movie path renders 300 frames. For graphics changes
compare 1× and 6× before/after. The C++17 Day 31 save fixture verifies that valid
version-1 saves retain their exact wire representation.

## Source map and invariants

| Location | Responsibility |
|---|---|
| `src/data.h` | Compile-time catalogs for supplies, upgrades, staff, marketing and locations |
| `src/game.*` | Deterministic economy and weather; no rendering or file I/O |
| `src/save.*` | Version-1 save parsing/serialization, slot metadata, bounds checks |
| `src/replay.*` | Bounded RGB day-animation decoder and seeking; no SDL |
| `src/main.cpp`, `original_ui.inc` | SDL input, original-layout rendering, career transitions, main-thread MCP dispatch |
| `src/mcp_game.*` | MCP/JSON-RPC envelope, game tool schemas, validation and domain mapping |
| `src/mcp_transport.*` | Private local socket listener and MCP stdio bridge; no game rules |
| `tests/` | Rules, codecs, old-save parity, SDL campaign, live stdio MCP |

For game rules and known approximations see [rules](docs/GAME_RULES.md) and
[reverse engineering](docs/REVERSE_ENGINEERING.md). Don't change economics and
UI presentation together by accident. SDL and MCP must share one actual
`GameState`; don't duplicate the simulation in an agent sidecar. Preserve the version-1
save format unless changing it deliberately, with compatibility fixtures.

Assets resolve from `LT_ASSETS`, `./assets`, or next to the executable. A
`scale.txt` chooses the resolution multiplier; `assets/upscale_2x` and
`assets/upscale_6x` are reproducible. The game stores three slots under
`LT_DATA_DIR` or the user's XDG data root. The original sprites and animation
reference are private and must not be redistributed. Original audio, loans,
month-end trends, and the full original event set are not implemented.

See [C++ modernization](docs/CXX_MODERNIZATION.md) and
[asset reconstruction](assets/remaster/README.md). Rebuild or inspect the
art pipeline with `tools/remaster/build_assets.py`, `verify.py`, and `upscale.py`.
Generated build products, saves, credentials and newly captured assets do not
belong in commits.

## Live local MCP

The normal game window starts the listener; deterministic `--playtest` and
`--movie` modes do not. `--mcp-stdio` relays standard newline-framed MCP JSON-RPC
to the existing game and never starts another simulation or SDL window.
The supported protocol version is `2025-06-18`, matching Kelir 0.5.5.
This is an MCP **stdio** integration, not a network/HTTP server.

- Default path: `$XDG_RUNTIME_DIR/lemonade-tycoon.sock`, or a private
  `/tmp/lemonade-tycoon-UID/game.sock` when XDG runtime is absent.
- Both processes can take `--mcp-socket /absolute/path/game.sock` or
  `LT_MCP_SOCKET`. Put it in a short, user-owned `0700` directory. A second
  game cannot steal the active endpoint. There is no TCP listener.
- Socket permissions are `0600`; both peers must be the same OS user.
  Dispatch is bounded, nonblocking and on the SDL thread. The endpoint does
  not expose shell, file paths, arbitrary state edits or other services.
- MCP actions can play and save the active career. Use `--no-mcp` when you
  don't want other local programs to control it. Tests must use independent
  saves and a separate socket.

The intended loop is `get_state` → `get_shop` → choose purchases and price →
`sell_day` → inspect the ledger → `next_morning`. Pass the current
`expected_day` for each transition. A second sale is rejected in results;
an old day number is rejected after advancing. Selling shows the results
screen immediately rather than requiring the agent to watch the animation.
`new_career` never overwrites an occupied slot. `save_stand` writes only the
currently selected career slot during planning. Use `get_shop` for valid
item IDs. Dollars are decimal; only the recipe price argument uses cents.

### Verified Kelir playtest

Kelir 0.5.5 with a local Qwen4 model discovered all 10 MCP tools, created a fresh
career (seed 20261218), chose its own actions, and saved on day 6. These values
came from the game's saved ledger, not just the model's summary.

| Day | Cups sold | Operating earnings | Cash after sales |
|---:|---:|---:|---:|
| 1 | 8 | $8.14 | $49.94 |
| 2 | 3 | $2.39 | $51.33 |
| 3 | 6 | $4.38 | $54.71 |
| 4 | 13 | $10.49 | $64.20 |
| 5 | 10 | $7.75 | $70.95 |

It bought $1 of ice for day 6 before saving, ending with $69.95, up $19.95
from the starting cash. This is one playthrough, not a model benchmark.
