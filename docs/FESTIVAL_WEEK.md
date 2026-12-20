# Festival Week (remake mode)

A seven-day challenge that sits **next to** Classic. Classic is untouched: same rules, same saves,
same 27-screenshot baseline (day 31, cash $110.16) and byte-identical C++17 v1 save fixture. Festival Week
has its own engine (`src/festival.*`), its own save files and its own MCP tools.

Goal: finish day 7 with at least **$95** from **$50**. Everything is integer cents.

## Rules in one page

- **Day** = plan in the morning, then three blocks (Morning, Rush, Late) at one of three locations.
- **Locations** (rent per day): Suburbs $0 (steady, small), Station $9 (a big Rush crowd, capacity-bound),
  Park $3 (weather- and event-sensitive, high variance).
- **Plan**: location, units of lemons/sugar/ice/cups to buy, pitcher recipe (lemons/sugar/ice), price in 5¢ steps,
  optional Cooler ($4, ice melts less) and Service stand ($3.50, more Rush capacity), and the festival choice.
- **Forecast is public; the realized weather is not.** It is rolled when you open the stand, from a keyed RNG
  (seed, day, location, channel), so watching, skipping, previewing, undoing or reloading cannot change an outcome.
- **Commit / Undo**: committing charges once and is exactly reversible until you open.
- **Losses are attributed**: every visitor who leaves without a cup is counted as lost to **Price** (too dear),
  **Capacity** (stand too busy) or **Stock** (ran out). The day report and the week result say which reason cost the
  most, with a rough counterfactual margin. That figure is an estimate, not a replay.
- **Trust** (start 40) moves with taste, price fairness and stock-outs and shifts arrivals, most in the Suburbs.
- **Festival finale (day 7, Park)**: book by day 5 (opens day 3) for $8 permit + $9 fee. Needs trust >= 50 and
  25 cups served. It doubles arrivals, raises what people will pay, and rain hurts. Booking locks the finale
  location, and the permit is not refundable. Declining or missing it is a legitimate path.
- **Not modeled**: labor and hiring, loans, long-term trends, multi-stand play (issue #9, not started).

The full constants are in [`docs/festival/config.txt`](festival/config.txt) (`festival-sim --print-config` style block).

## Playing it

Title screen → **Festival Week** in the new mode chooser → pick one of three Festival slots.
Classic now costs **one extra click or key press** (Classic is the highlighted default in the chooser).

| Phase | Keys (mouse buttons do the same) |
|---|---|
| Planning | Up/Down or Tab move focus, Left/Right adjust, Enter commit, R reset, Esc save and exit |
| Ready | Enter/Space open, U or Backspace undo |
| Open | Space watch the next block, S or Enter skip to close |
| Report | Enter/Space next morning |
| Finished | R retry same seed, N new seed, Esc exit |

The Festival screens draw with filled rectangles, the Classic heading font and SDL's built-in 8x8 debug font
for body text. The decoded Classic body glyphs lack `$ % ( ) +`, so they were not usable. It is readable but
deliberately plain; nicer art is not part of this change. Saves are `festival-slot{1..3}.sav` under the data
directory (`lt-festival-save 1`, checksummed, atomic write) and never touch Classic `slotN.sav`.

## MCP tools

Eleven tools, namespaced `festival_*`, schema id `festival-week/1`. The ten Classic tools are unchanged.
`festival_get_state`, `festival_new_week(seed)`, `festival_preview`, `festival_commit`, `festival_undo`,
`festival_open`, `festival_step`, `festival_skip`, `festival_next`, `festival_week_result`, `festival_save`.
Mutations need `expected_day` and `revision` from `festival_get_state`; stale calls are rejected without any
change. Money is in cents. A week started over MCP is the same one on screen (one shared state).
While Festival Week owns the screen, Classic `new_career` is refused (it needs the title).

Opt-in evidence capture: `LT_FESTIVAL_SHOT_DIR=/dir` writes a BMP after each festival state change.

## Balance evidence (headless, reproducible)

```sh
cmake --build build --target festival-sim
./build/festival-sim --split tuning  --seeds 1000   # seeds picked while tuning
./build/festival-sim --split holdout --seeds 1000   # never used while tuning
./build/festival-sim --split storm   --seeds 1000   # wet, hard weeks
```

Reports are in [`docs/festival/`](festival/). Five scripted policies play the identical seeds. Headline,
holdout split (1000 weeks each; clear = final cash >= $95):

| policy | clear % | median final cash |
|---|---|---|
| suburb-margin (never leaves Suburbs) | 95.5 | $108.70 |
| station-throughput | 94.9 | $112.76 |
| festival-bet | 80.9 | $111.91 |
| adaptive (reads trust, forecast, stock) | 86.3 | $120.69 |
| idle (do nothing) | 0.0 | $50.00 |

On the storm split the same policies clear 61 / 71 / 41 / 47 / 0 %.

**What these numbers do and do not say.** Idle never clears and nobody goes bankrupt, so there is no
waiting exploit and no cliff. But the targets I set for balance were **not all met**:

- The simplest policy (stay in the Suburbs, tune margin) clears 95%. At normal weather the target is **easy**;
  the challenge lives in the storm split and in how much you beat the target by.
- The adaptive policy beats each other policy on about 75% of paired seeds (my goal was about 60% or less), and the
  spread of medians is about $12, wider than my <$10 goal. The festival finale is therefore a high-variance
  upside, not a clearly better strategy, and arguably too strong for a policy that reads the forecast.
- Scripted policies are not players. These runs show the rules are consistent and not trivially broken,
  **not that the mode is fun**. No human playtest has been done.

## Independent agent playtest


An independent **AI agent** (a separate Claude Code instance started in a
scratch folder, with no access to the source) played the game through the MCP
tools only. "14 days" was interpreted as **two full 7-day Festival Weeks**
(seeds 101 and 202). It is not a human playtest, cannot judge fun, and did not
test mouse or keyboard input. Its full report is in
[festival/agent-playtest-report.md](festival/agent-playtest-report.md); picked
screenshots are in `festival/shots/agent_*.png`.

| Run | Seed | Daily cash | Final | Target $95 |
|---|---|---|---:|---|
| A | 101 | 58.20, 65.45, 70.07, 80.47, 90.26, 98.11, 109.41 | $109.41 | cleared |
| B | 202 | 49.00, 54.64, 54.11, 65.03, 73.54, 86.07, 98.40 | $98.40 | cleared |

Run A booked, then declined, the finale and suffered stock-outs on days 6-7.
Run B tested the Station on day 1 (net -$1.00) and took the Park finale on day
7: 82 arrivals, 38 served, 28 lost to capacity, 16 to price. It skipped the
$3.50 service upgrade, which would have helped. The agent found price the
clearest decision, the Suburbs dominant on most days, and the finale payoff
unclear before booking. Each location and the cooler had very few samples, so
those impressions are weak evidence.

Defects it reported, and what happened:

| Finding | Status |
|---|---|
| Headline "net of stock and fees" disagreed with the cash change | Fixed (wording) |
| `festival: "maybe"` silently accepted | Fixed and tested |
| Placeholder `today.weather` visible while Ready | Fixed and tested |
| Schema allows 0-100 per item, real stock cap is 40 | Fixed: per-item max now equals the real cap (100/80/40/40) |
| `cups_possible` over-promises and does not name the limiting ingredient | Fixed: preview returns `limiting_input` |
| Preview `quality_pct` differs from actual on hot days | Mitigated: labelled an estimate via `quality_note`; the number itself still differs |
| Validation reports only the first bad field | **Not fixed** |
| Revision number jumps by 3 after skip | Fixed: skip is one revision |

### Round 2 (seeds 303 and 404, a fresh agent)

Report: [festival/agent-playtest-report-2.md](festival/agent-playtest-report-2.md);
screenshots `festival/shots/agent2_*.png`. Same caveats: an AI agent, not a human.

| Run | Seed | Final | Target $95 |
|---|---|---|---|
| A | 303 | $69.34 | **missed** (overpriced day 1, two rain days, booked finale gave no uplift) |
| B | 404 | $118.10 | cleared (Park every day, declined the finale) |

New observations: the Park beat the Suburbs every day in both runs, and the
agent never tried the Station or the cooler. It saw the finale as a gamble with no
stated upside from one sample. Rain days are the main unavoidable variance, and the
headline does not reconcile with the cash change by eye. It found one real defect:
the recipe schema allowed sugar up to 8 while the game rejects over 5. That is fixed
(ranges are now generated from the engine config) and covered by `mcp_play.py`.

Round 2 played a build from **before** these later fixes: slot reuse after a
finished week, refusing a day-1 `decline`, optional `buy_*` arguments, and the schema
ranges. They are verified by `mcp_play.py` and the UI tests, not by a third agent
run. The agent could not view BMPs, so the screenshots were picked by position.

## Roadmap status and open gaps

Issue #9 (campaigns, progression, multi-stand) is **not implemented, on purpose**. Its own text says
not to start until the vertical slice has passed the balance **and human playtest** gate, and to split the
work into separate follow-up PRs. That gate is not met: no human has played this mode, and three balance
targets are missed (see above). Starting multi-stand play, supplier packs, rival stalls or delegation
now would add untested economy on top of an unproven slice. The follow-up order the issue asks for stays
valid; each experiment needs a player question, a ship/kill criterion and a disable switch first.

Known gaps in this slice, none hidden:

- **Labor** is not modeled (issue #3).
- **No human playtest.** The playtests are an AI agent's (two rounds) plus the simulator.
- **No real Kelir run.** The MCP tools were exercised by `tests/mcp_play.py` and by Claude Code sub-agents.
- **Forecast** is a temperature band plus rain chance, not a demand range.
- **UI**: primitives and the SDL debug font only, no town map. Screenshots exist at 1x (and 2x, locally);
  there is no 6x or letterbox capture. The click test drives the real hit-testing and button actions by
  setting the pointer state the event loop would set; it does not push SDL events through the decoder.
- **Balance**: sensitivity sweeps (demand, spoilage, rent, entry fee, throughput) are not in the repo
  although `festival-sim` supports overrides. `festival-sim-smoke` (200 weeks per policy) runs in CTest
  and fails on any bankruptcy or an idle week that clears; it does not enforce the balance goals.
- **Save integrity** is an unkeyed checksum: it detects corruption, not deliberate edits. A hand-edited
  save with a recomputed checksum can set cash or the paid total. Saves are local files only.
- **Autosave while the stand is open** exists in the UI; MCP `festival_save` is limited to planning and
  report. Resume from an Open day is covered by the engine round-trip test, not by a UI test.
- **Overnight spoilage** rounds up, so any nonzero lemon or ice stock loses at least one unit a night;
  the cooler therefore helps little on small stock.
- **Validation** reports only the first bad field.
- **Slots**: `festival_new_week` takes a free slot, or reuses the slot of the week just finished. It
  never overwrites a week still in progress, so with three unfinished weeks it refuses. Pass the same
  seed to retry a week.
