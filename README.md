# Lemonade Tycoon, back in business 🍋

**You have $50, a folding stand, and a weather forecast. Can you make it to Day 30?**

Raise the price and watch customers walk. Buy too much ice and watch tomorrow's profit melt away. On the right day, move downtown, sell out before closing, and buy the juicer that makes tomorrow a little easier.

![Lemonade Tycoon title screen](shots/01_title.png)

### What you can play

- **Run the whole stand.** Shop for supplies, tune the recipe, set prices, pick from ten locations, hire staff, and decide which of thirteen upgrades is worth the cash.
- **Make a decision. See what it cost.** Weather, taste, traffic, stock and service speed all affect sales. The end-of-day ledger shows where your money went.
- **Keep a career going.** Three save slots, forecasts, a profit chart, and the original-look art and day animation, with optional high-resolution assets.
- **Let your agent run the stand.** Any local MCP client that supports stdio can read the forecast, buy supplies, sell a day, and save the **same stand you see on screen**. No screen scraping or separate game world.

[Watch a 10-second gameplay tour](shots/playtest-10s.mp4) · [How the business rules work](docs/GAME_RULES.md)

## A day at the stand

| Before opening | During the rush |
| --- | --- |
| ![Buy lemon packs on the Supplies screen](shots/02_main_supplies.png) | ![Watch customers and live sales on a rainy afternoon](shots/11_day_mid.png) |
| **Stock up.** Buy enough for the forecast without tying up all your cash. | **Watch it play out.** See customers approach and cups sell even when the weather turns. |
| ![Adjust lemons, sugar, and ice in the Recipe screen](shots/04_recipe.png) | ![Review sales, stock costs, and customer satisfaction](shots/13_day1_results.png) |
| **Tweak the recipe.** A balanced pitcher is no good if the price scares everyone away. | **Count the take.** Separate sales from lost stock, rent, wages, and advertising. |
| ![Shop for a juicer on the Upgrades screen](shots/05_upgrades.png) | ![Game over after running out of cash](shots/26_bankrupt.png) |
| **Reinvest.** A better juicer can stretch the same supply of lemons further. | **Or start over.** If the cash runs out, the stand closes. |

[More screenshots in 4K](shots/4k/) · [Browse all 27 captures](shots/)

## Play

On Linux, install CMake, a recent C++ compiler, SDL3 3.4+, libpng, zlib, JsonCpp, and [uv](https://docs.astral.sh/uv/). Extract the sprites locally from your own copy of Lemonade Tycoon 2002 v1.1.4; do not commit or redistribute them:

```bash
uv run tools_extract_rb.py /path/to/Lemonade.RB
cmake -S . -B build
cmake --build build -j
./build/lemonade-tycoon-native
```

If your compiler doesn't support C++26 preview, add `-DLT_CXX_STANDARD=23` to the first command. Use the mouse to run the stand, **F1–F7** for tabs, **Space/Enter** to sell or advance, and **S** to save.

Extracted sprites are ignored by Git. High-resolution derivative packs are not included. Screenshots, captured UI images, the captured day animation, and the extracted pixel-glyph data remain in this repository; their publication rights require review.

## Festival Week (new, optional)

A seven-day challenge beside Classic: start with $50, reach $95, choose between Suburbs, Station and Park, read a forecast you can trust only so far, and decide whether to gamble on the day-7 festival finale. Every lost customer is attributed to price, capacity or stock. Pick it in the mode chooser after the title screen (Classic stays the default; it costs one extra click). Agents get eleven `festival_*` MCP tools on the same live game.

Read [docs/FESTIVAL_WEEK.md](docs/FESTIVAL_WEEK.md) for the rules, controls, balance reports and an honest list of what is **not** done or not proven (no human playtest, labor not modeled, balance targets partly missed, plain debug-font UI).

## Let your agent run the stand

Start the game, then connect any local client that supports MCP over stdio. Set its server command to the game's binary with the argument `--mcp-stdio`. Your agent can take over the live stand while you watch the results appear in the game window.

**Give it a challenge:** “Start a fresh stand with $50. Play five days and finish with more cash than you started with.” In one verified run, an agent finished with **$69.95**, including ice for the next morning.

**Example client:** [Kelir](https://github.com/adhikasp/kelir) · [Copy the example configuration](examples/kelir-mcp.toml) · [Kelir's MCP setup guide](https://github.com/adhikasp/kelir/blob/v0.5.5/docs/reference/mcp.md)

Use a fresh career if you don't want the agent changing your existing stand. Start with `--no-mcp` if you're playing solo.

[Build, tests, MCP protocol, and contributor notes](AGENTS.md).

This is an unofficial recreation of the 2002 PC game. It is not affiliated with its rights holders. Original sprite data must be supplied from your own game; retained captures and other original-derived material are not represented as cleared for redistribution.
