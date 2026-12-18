# Reverse-engineering notes — Lemonade Tycoon (2002, Hexacto, PC v1.1.4)

Everything here was learned from the game files found on archive.org (the ISO in the author's scratch area) and from running the original under Wine.

## 1. What's in the box

`lemonade-tycoon-2002.iso` → `sw/Lemonade Tycoon/`:

| File | Size | Notes |
|---|---|---|
| `Lemonade.exe` | PE32 Windows executable | original game |
| `Lemonade.RB` | 3,369,027 B | image archive (all art) |
| `Lemonade.dat` | 354 B | encrypted/compressed blob (not needed for the rewrite) |
| `fmod.dll` | FMOD sound library | original sound; unused by the rewrite |

The game runs on Linux with plain Wine (`wow/bin/wine`), 640×480 window, no dependencies beyond the bundled DLLs.

## 2. The `Lemonade.RB` image archive

A flat container with **506 records**; 245 of them decode to images (the rest are tiny/duplicate/sound-ish chunks skipped by the decoder).

Each record is an 18-byte header followed by a zlib stream:

| offset | type | field |
|---|---|---|
| 0 | u16 | width |
| 2 | u16 | height |
| 4 | u16 | bits per pixel (2 = RGB565, 3 = RGB888, 4 = grayscale) |
| 6 | u32 | compressed length |
| 10 | u32 | uncompressed length |
| 14 | 4 bytes | magic `27 12 74 19` |
| 18 | … | zlib stream (`78 xx …`) |

Decoder: scan for the 4-byte magic, check the next byte is `0x78`, read the header 14 bytes before it, `zlib.decompress`. Output pixel formats:

- **bpp 2** — RGB565, little-endian (not big-endian): `r=(v>>11)&31`, `g=(v>>5)&63`, `b=v&31`, expanded to 8 bit. Transparent areas are stored as magenta `0xF81F` (rendered `(255,0,255)`) and turned into a colour key by the rewrite.
- **bpp 3** — RGB888.
- **bpp 4** — 8-bit grayscale.

`tools_extract_rb.py` reproduces the extraction (needs Pillow); `assets/sprites/<idx>_<offset>_<w>x<h>_b<bpp>.png` keeps the original record index.

Notable records:

| idx | size | content |
|---|---|---|
| 148 | 640×480 | title art (Lemonade Tycoon stand) |
| 141, 110 | 640×480 / 369×135 | logo variants |
| 100, 026, 081, 106, 010, 058, 061, 111, 082, 095 | 300×240 | the 10 location scenes used in the rewrite |
| 141/144/145/147 | 640×480 | original backgrounds (green stripes, paper, etc.) |
| 221, 233, 234 | various | original supplies/upgrade/panel frames |
| 003/004/005, 011, 027, 062, 096, 101, 112 | 300×240 | animated variants of the scenes |

## 3. Executable analysis

Ghidra 12.2 (JDK 25) headless on `Lemonade.exe` → `decompiled.c` with **1,615 functions**.

Highlights from the decompilation (file line numbers in the scratch `lt_decomp.c`):

- `FUN_0044f1a0` — LCG random number generator; `FUN_0044f260` — `random(min,max)` wrapper. Callers appear in the day logic and UI.
- `FUN_0040fcb0` (~line 4592) — **day initialisation**: increments the day counter (`+0x7c`), rolls today's temperatures (`+0x80/+0x84/+0x88`, clamped 10–40 °C, adjusted by a modifier table at `+0x57d4`), draws weather from weights `{10, 20, 20, 20, 20, 10}`, advances trend counters (`+0x70/+0x74/+0x78`, 0–5) and checks `day % 0x1e == 0` for month end.
- `FUN_00410140` (~line 4794) — **day simulation**: forecast tweaks, satisfaction/popularity updates, cash (`+0x54`), rent (`+0x5c`), earnings (`+0x60`), location info pointer (`+0x98`).
- The UI is a fixed 640×480, 7-tab layout; window coordinates measured from live screenshots match the constants in the binary.

## 4. In-game measurements (original, run under Wine)

- Tabs at y≈84, x≈35/76/121/173/222/268/308.
- Dialog buttons: OK (441,266), Cancel (215,414), Buy (275,414), Start Day (258,463).
- Supplies: 3 pack buttons per ingredient; the count shown is the total after purchase; packs that would exceed a stock cap are disabled (lemon cap 96, cup packs 225/400 stay dim with a 200 cap).
- Recipe: cups per pitcher = `lemons + 2 × (sugar + ice)` (verified: 4/2/2 → 12 cups; adding 2 ice → 16). Cost per cup is displayed live.
- **Day-1 measurement** (bought 48 lemons $9.60, 50 sugar $15.00, 200 ice $3.00, 75 cups $1.00 = $28.60; recipe 4/2/2; $1.00/cup; Suburbs):
  - Revenue 12 cups = $12.00
  - Stock used $3.32 (8 lemons, 4 sugar, 4 ice, 12 cups = 2 pitchers' worth of ingredients for 12 cups)
  - Stock lost $2.64 ("176 ice cubes melted" × $0.015)
  - Gross margin 50.3%, earnings $6.04, satisfaction 85%, missed 2 sales, "new profit record"
  - Inventory after: 40 lemons, 46 sugar, 0 ice, 63 cups; cash $23.40.
- **Full data extracted from the original UI**:
  - 13 upgrades: High Output Citrus Juicer 49.99, ShadeMaker 3000 Canopy 129.99, Miracle 9000 Power Juicer 149.99, EZserve Cash Register 249.99, Mr. Fridge 249.99, Ice-O-Matic Ice Dispenser 399.99, Classic Stand 449.99, High-Five Sound System 799.99, Lemon Stand 999.99, Bright Lights Neon System 1,249.99, Take2 Lemonade Dispenser 1,599.99, High Output Automatic Ice Maker 2,099.99, Castle Stand 9,999.99.
  - 2 staff: Martine the Cashier $60/day, Simon The Lemon $80/day.
  - 10 locations with rents: Suburbs 0, Park 10, Downtown 30, Train Station 30, Beach 40, Mall 50, Marina 50, Old Square 100, Magic Gardens 100, Hexa-Stad 150.
  - Supplies packs: lemons 12/24/48 = 4.80/7.20/9.60; sugar 12/20/50 = 4.80/7.00/15.00; ice 50/200/500 = 1.00/3.00/5.00; cups 75/225/400 = 1.00/2.35/3.75.
- Strings in the binary (`Lemonade.exe` + `.RB`) confirm the original wording for panels ("Earnings", "Profit", "Earnings for the day", "BANKRUPTCY!", tips, etc.).

## 5. What was reproduced vs approximated

Reproduced exactly: all names, prices, pack sizes, rents, stock caps, the cups-per-pitcher formula, the ledger layout and wording, the 7-tab screen flow, title/slot/name flow, bankruptcy.

Calibrated approximations (the original's exact formulas were not fully recovered from the decompile in the time available): demand response to price/weather/temperature/satisfaction, missed-sale rate, satisfaction update, upgrade effect magnitudes, ice melt fraction (measured ≈ 0.9 in the original; the rewrite uses 1.0 without upgrades), location traffic multipliers (chosen so each rent is payable at ~$1/cup). See `docs/GAME_RULES.md`.

## 6. Rebuilding the extractor

```bash
# needs Pillow, and the original sw/Lemonade Tycoon/Lemonade.RB next to it
uv run --with pillow python tools_extract_rb.py
```

The extracted PNGs are already committed in `assets/sprites/` (private repo only).

## 4. Original UI reconstruction (2026-12-18)

The app UI is rebuilt from the live 2002 v1.1.4 reference under Wine:

- Sprites are the original archive records referenced by index, with multi-state
  slices stacked vertically (tabs 50 px slices, bottom buttons 25 px, etc.).
  Coordinates came from matching each sprite against the reference screenshots.
- Text uses pixel glyphs extracted from the game's own font sheets (045 body,
  046 small, 048 headings, 049 table); masks are in `src/glyphs.h` and the
  renderer is `src/original_ui.inc`.
- `assets/sprites/900_topbar.png` is the reconstructed top bar (mapped 032
  gradient plus static original icons; dynamic counts/cash are drawn over it).
- Main tabs map to their original art: Results, Locations, Upgrades, Staff,
  Marketing, Recipe, Supplies. The ten location scenes use the 300x240 scene
  records from `assets/sprites/`.
