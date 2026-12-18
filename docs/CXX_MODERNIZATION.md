# Modern C++ and SDL3

The default is the C++26 preview dialect. C++23 is the currently published ISO
standard; C++26 is an ISO draft. The reference build uses GCC 16.2.1 and its
libstdc++, CMake 4.5.1, SDL 3.4.22, libpng 1.6.59, and zlib 1.4. System package
managers supply those libraries; the project does not download or vendor them.

The SDL front end uses SDL3 directly: explicit texture filtering and logical
presentation, renderer-aware pointer coordinates, and SDL3's text input lifecycle.
The previous SDL2 compatibility and unused SDL_ttf render path are no longer build
dependencies. The original bitmap fonts and assets remain unchanged.

## Testable boundaries

- **Game rules** own the deterministic state, forecast, economy, and day transition.
  Fixed-size compile-time catalogs and inventory remove dynamic or oversized tables.
- **Version-1 save codec** is stream-testable, reports parse errors with
  `std::expected`, and rejects bad tags, indexes, flags, and history sizes before
  exposing state to the UI. Valid existing saves retain the same bytes.
- **Replay codec** validates binary extents and tile positions independently of
  SDL using `std::span`, C++26 checked `span::at` when available, and C++23 range
  chunking. Texture upload is the front end's only replay responsibility.
- **SDL front end** owns presentation and input. Its existing headless modes are
  also regression tests; failed screenshots no longer count as successful captures.

Build the stable fallback with `-DLT_CXX_STANDARD=23` or run logic tests without
SDL with `-DLT_BUILD_GAME=OFF`. We don't require experimental compiler reflection
or modules to split ordinary source files into independently testable targets.

## Before/after verification

Reference input: the unmodified C++17 build at `44ebbad`, with its assets and
default seeded gameplay, compared with the native SDL3 build on Linux x86-64.

- All 27 1× and all 27 6× BMP captures matched byte for byte.
- All 300 frames of the 10-second gameplay movie matched byte for byte.
- The full 30-day ledger, campaign save, save/load result, and forced bankruptcy
  matched. The original C++17 save is a regression fixture in the repository.
- Confirmed new-career text entry, save loading, keyboard navigation, and
  day advancement in both a normal Wayland window and letterboxed fullscreen
  using scripted SDL events. Day 32 saves matched the original build.
- All four CTest targets passed under GCC in C++26 and C++23 modes and under
  Clang 23 in C++26 mode. The three SDL-free cases also passed under
  AddressSanitizer and UndefinedBehaviorSanitizer.

These checks don't imply a native Windows/macOS runtime verification.
