# Lemonade Tycoon, back in business 🍋

**You have $50, a folding stand, and a weather forecast. Can you make it to Day 30?**

Raise the price and watch customers walk. Buy too much ice and watch tomorrow's profit melt away. On the right day, move downtown, sell out before closing, and buy the juicer that makes tomorrow a little easier.

![Lemonade Tycoon title screen](shots/01_title.png)

### What you can play

- **Run the whole stand.** Shop for supplies, tune the recipe, set prices, pick from ten locations, hire staff, and decide which of thirteen upgrades is worth the cash.
- **Make a decision. See what it cost.** Weather, taste, traffic, stock and service speed all affect sales. The end-of-day ledger shows where your money went.
- **Keep a career going.** Three save slots, forecasts, a profit chart, and the original-look art and day animation, with optional high-resolution assets.
- **Hand the stand to an AI.** Point Kelir or another local MCP client at the running game. It can read the forecast, buy supplies, sell a day, and save the **same stand you see on screen**. No screen scraping, and no separate game world.

[Watch a 10-second gameplay tour](shots/playtest-10s.mp4) · [See the 4K screenshots](shots/4k/) · [How the business rules work](docs/GAME_RULES.md)

## Play

On Linux, install CMake, a recent C++ compiler, SDL3 3.4+, libpng, zlib, and JsonCpp. Then:

```bash
cmake -S . -B build
cmake --build build -j
./build/lemonade-tycoon-native
```

If your compiler doesn't support C++26 preview, add `-DLT_CXX_STANDARD=23` to the first command. Use the mouse to run the stand, **F1–F7** for tabs, **Space/Enter** to sell or advance, and **S** to save.

For the high-resolution look:

```bash
LT_ASSETS=assets/upscale_6x ./build/lemonade-tycoon-native
```

## Let Kelir take a turn

Keep the game open. Add this entry to your [Kelir MCP config](https://github.com/adhikasp/kelir/blob/v0.5.5/docs/reference/mcp.md), replacing the binary path:

```toml
[mcp.servers.lemonade]
command = "/absolute/path/to/build/lemonade-tycoon-native"
args = ["--mcp-stdio"]
description = "Play the live Lemonade Tycoon stand"
```

Try `kelir mcp lemonade get_state` to confirm it's connected, then give Kelir a challenge: **“Start a fresh stand with $50. Play five days and finish with more cash than you started with.”** In a verified run, Kelir grew its $50 stake to $69.95 after five days and stocked ice for the next morning. An MCP tool can change the active stand and save to its selected slot, so use a fresh career for experiments. Start the game with `--no-mcp` when you want to play without an agent.

[Build, tests, MCP protocol, and contributor notes](AGENTS.md).

This is a private recreation of the 2002 PC game. The original art is included for reference in this repository and must not be redistributed.
