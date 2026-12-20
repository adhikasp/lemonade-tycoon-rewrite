# Festival Week blind playtest report (re-test)

Player: an AI agent. I used only the tool descriptions and the game's replies. Money is in cents in the API; I write dollars below.
Recipe notation: lemons/sugar/ice per 10-cup pitcher. Every cash figure is cash at the end of the day.

## Run A: seed 303: MISSED, $69.34 of $95.00

| Day | Loc | Price | Plan (buy L/S/I/C, recipe, extras) | Forecast text | Arrived / served | Lost (price / capacity / stock) | Weather | Cash end |
|---|---|---|---|---|---|---|---|---|
| 1 | Suburbs | $1.00 | 18/12/18/60, 3/2/3 | 16-22 C, 40% chance of rain | 14 / 2 | 12 / 0 / 0 | rain, 13 C | $41.80 |
| 2 | Suburbs | $0.60 | 10/5/20/10, 3/2/3 | 22-28 C, 5% chance of rain | 21 / 19 | 2 / 0 / 0 | sunny, 23 C | $48.60 |
| 3 | Park | $0.65 | 14/0/20/0, 3/2/3 | 21-27 C, 45% chance of rain | 45 / 37 | 2 / 6 / 0 | sunny, 22 C | $65.15 |
| 4 | Park | $0.70 | 8/14/40/50, 3/2/3, service upgrade, festival=book | 19-25 C, 40% chance of rain | 45 / 34 | 8 / 3 / 0 | sunny, 22 C | $66.05 |
| 5 | Park | $0.70 | 14/6/15/30, 3/2/4 | 25-31 C, 45% chance of rain | 9 / 9 | 0 / 0 / 0 | rain, 23 C | $62.70 |
| 6 | Park | $0.65 | 8/2/12/12, 3/2/3 | 17-23 C, 20% chance of rain | 10 / 5 | 5 / 0 / 0 | rain, 18 C | $59.43 |
| 7 (finale) | Park | $0.85 | 16/10/30/44, 3/2/3 | 19-25 C, 20% chance of rain | 41 / 33 | 8 / 0 / 0 | cloudy, 21 C | $69.34 |

Loss reasons for the whole week (`festival_week_result`): lost_price 37, lost_capacity 9, lost_stock 0. Waste $9.55, purchases $47.01, fees $17.00, rent $12.00, upgrades $3.50.

Why each day, and did the previous report tell me what to change?
1. I had no information yet, so I picked a round $1.00 at the Suburbs. The report ("Price scared people off: 12 walked away, 2 bought.") told me exactly what to change.
2. I cut the price to $0.60 after that report, and the hot forecast gave quality 100 in the preview. The headline was clear and the fix worked.
3. I tried the Park because the tagline said "Weather and events". Arrivals jumped from 21 to 45. Nothing in the day-2 report hinted at this, so I found it by exploring.
4. The report said "The line overflowed: 6 customers left, about $2.82". I bought the service upgrade ($3.50) and booked the festival because trust and served were both over the thresholds.
5. The report didn't help here. The forecast said 45% rain and it rained. I stayed at the Park and spent $6.65 on stock for 9 customers.
6. The forecast said 20% rain and it rained again. I had no report-driven reason to change. I'd have wanted a "rain is common at the Park" signal.
7. The finale is locked to the Park. I raised the price to $0.85 and bought 44 cups, expecting a big crowd. Only 41 people arrived, about the same as an ordinary Park day, and 67 cups were left over.

Verdict text: "Missed the target by $25.66 ($69.34 of $95.00)." Counterfactual: "Estimate: 9 customers left a full line, about $4.59 more at your average margin (a rough guide, not a replay)."
Was it correct and useful? The arithmetic is correct. It is not very useful, because it names only the $4.59 capacity loss against a $25.66 gap. The real causes were day 1's overpricing (12 lost to price), two rain days, $9.55 of waste and the $17 festival fees. The 37 customers lost to price get no dollar value in the cue.

## Run B: seed 404: CLEARED, $118.10 of $95.00

| Day | Loc | Price | Plan (buy L/S/I/C, recipe, extras) | Forecast text | Arrived / served | Lost (price / capacity / stock) | Weather | Cash end |
|---|---|---|---|---|---|---|---|---|
| 1 | Park | $0.60 | 12/8/12/40, 3/2/3 | 16-22 C, 35% chance of rain | 35 / 31 | 4 / 0 / 0 | sunny, 17 C | $58.80 |
| 2 | Park | $0.70 | 15/10/24/40, 3/2/4, service upgrade | 24-30 C, 5% chance of rain | 37 / 34 | 3 / 0 / 0 | sunny, 28 C | $67.75 |
| 3 | Park | $0.75 | 15/10/30/35, 3/2/4, festival=decline | 27-33 C, 25% chance of rain | 41 / 34 | 7 / 0 / 0 | sunny, 30 C | $81.90 |
| 4 | Park | $0.65 | 11/6/15/30, 3/2/3 | 19-25 C, 40% chance of rain | 7 / 4 | 3 / 0 / 0 | rain, 19 C | $75.60 |
| 5 | Park | $0.75 | 6/3/15/10, 3/2/4 | 23-29 C, 5% chance of rain | 28 / 23 | 5 / 0 / 0 | cloudy, 25 C | $86.70 |
| 6 | Park | $0.75 | 8/6/25/20, 3/2/4 | 27-33 C, 35% chance of rain | 35 / 33 | 2 / 0 / 0 | cloudy, 31 C | $103.40 |
| 7 | Park | $0.75 | 12/8/20/25, 3/2/4 | 25-31 C, 5% chance of rain | 39 / 32 | 5 / 2 / 0 | cloudy, 25 C | $118.10 |

Week totals: lost_price 29, lost_capacity 2, lost_stock 0. Purchases $43.90, rent $21.00, upgrades $3.50, waste $4.85, fees $0.

Why each day:
1. I applied run A's lesson: the Park, a moderate price, and lean stock. The report ("A steady day: 31 served, $9.64...") confirmed it.
2. Hot forecast, so I raised the price, added ice and bought service because the capacity cap would otherwise bind.
3. I declined the festival because run A's finale gave no uplift (see below). The day made +$14.15 of cash.
4. I kept a mild price. It rained at 40% and I made nothing, so the report offered no action.
5. Hot forecast, 5% rain, so I went back to $0.75.
6. I cleared the target here (cash $103.40) and kept the same recipe.
7. I bought only what I needed and ended at $118.10.

Verdict text: "Cleared: $118.10 against a $95.00 target." Counterfactual: "Estimate: 2 customers left a full line, about $1.02 more at your average margin (a rough guide, not a replay)." For a win this is accurate and harmless.

## Judgement

**Were decisions meaningful?**
- Price was meaningful. $1.00 versus $0.60 was the difference between 2 and 19 served.
- Location was meaningful. The Park roughly doubled arrivals over the Suburbs, with only $3 rent.
- The recipe had a clear optimum that moves with temperature. 3/2/3 gave 84 to 92 and 3/2/4 gave 100 on hot days. With more lemons, sugar or ice quality dropped (for example 5 lemons gave 42 and 4/4/5 gave 36).
- Dominant option: **the Park beat the Suburbs on every day in both runs.** The Station is never worth trying at $9 rent, so I never tried it. The cooler ($4) also never seemed necessary. I can't judge those two properly.
- Rain is the big unavoidable variance. At the Park, 40% to 45% rain means about a coin flip of losing the day. Rain days made $2.60 to $6.30 of revenue against $20 to $28 on dry days.
- The festival looked like a trap in my one sample. Run A: permit $8 plus fee $9 plus a locked location, for 41 arrivals and 33 served. That is below ordinary Park days of 45 and 37. I never learned what booking promises, and nothing in the state or preview explains the payoff. Run B declined and cleared with 4 days to spare. **As presented, it is a gamble with no stated upside, so it isn't an interesting one.** I only have one sample, so I can't say if the finale ever pays off.

**Confusing or misleading behaviour**
- `festival_get_state.limits` says `"max_lemons":6,"max_sugar":5,"max_ice":8` per pitcher. The tool schema says 8 for all three. A recipe with sugar 8 is rejected: `ERROR: bad_recipe: recipe amount out of range`. The schema and the game disagree, and the error doesn't give the real maximum.
- Schema-level errors are terse: `ERROR: Integer out of range: location` (for location 5) and `ERROR: Integer out of range: buy_lemons` (for 41).
- The over-limit buy check does work: `ERROR: stock_cap: storage is limited to 100 of that item` (cups 100 on top of 15 held) and `...limited to 40 of that item` (lemons 40 plus 2 held). It doesn't say which item, or how many you can still buy. The per-item maximum in the schema (100/80/40/40) matches the caps in `stock_caps`, but only on empty stock.
- The weather forecasts understate rain's impact. A "20% chance" came true on run A day 6.
- On day 1 of run A, the first call after `festival_undo` with the old revision gave `ERROR: stale: the state revision changed. Read festival_get_state.` That is clear and correct.
- A deliberately bad price of 103 returned `ERROR: bad_price: price must be $0.25..$3.00 in $0.05 steps`. That is a good message.
- Stale day: `ERROR: stale: the day changed. Read festival_get_state.` Good.
- `festival_preview` accepts `festival: "maybe"` as `ERROR: bad_festival: festival must be none, book or decline.` Good. But the docs never explain the difference between `none` (decide later) and `decline` (final). I worked it out from the state text ("You passed on the festival. Day 7 is a normal day.").
- The state JSON is large (about 100 lines) on every call, and `today.headline` is an empty string mid-day.
- The festival block reads "permit $8.00 now, $9.00 on day 7", but the fee charged on day 7 showed up as `event_fee_cents: 900`, so the permit and fee are two separate charges ($8 on booking and $9 on the day). The wording could confuse.
- With the festival booked, the other two locations show `locked: true` with the reason "The booked festival finale is at the Park (forfeit it to play elsewhere)." That is clear, but I found no way to forfeit.

**Extra checks (re-test)**
- Does `festival_preview` say which ingredient limits the cups? **Yes.** It returns `"limiting_input":"cups"` or `"lemons"` or `"sugar"`. For a 5-lemon recipe it returned `cups_possible: 40, limiting_input: lemons`. That is clear and I used it every day.
- Is the quality figure clearly an estimate? **Yes.** It carries `"quality_note":"estimate at the forecast midpoint temperature; the realized temperature can differ on hot or cold days"`. In practice it was off on the days it rained or the temperature missed the midpoint: run A day 1 preview 84 (at 100 cents, 3/2/3) vs actual 76 (13 C), and run A day 5 preview 100 vs actual 84 (23 C instead of the 28 midpoint). Run A day 2 preview 100 vs actual 92.
- Per-item buy maximum versus what the game accepts: **consistent for buys** (schema 100/80/40/40 equals the caps), but only when stock is empty. With stock held, over-cap buys are rejected at commit and preview with the `stock_cap` error. **Inconsistent for recipes** (see above).
- Revision number after `festival_skip`: **easy to follow.** Each mutating call adds 1 and `skip` counts as one call regardless of how many blocks it resolves (A day 2: commit to 9, open to 10, skip to 11). A step run is open (+1) then three steps (+1 each). I never lost track.
- Is the day headline consistent with the cash change? **Roughly, and the headline admits it.** The headline says "$7.66 after ingredients used and fees (cash also reflects what you bought)". On A day 2 cash rose $6.80 while the headline said $7.66, and I could not fully reconcile the two from the fields given (the headline counts ingredients used, cash counts ingredients bought). It is still hard for a player to reconcile by eye, because the headline and the cash delta rarely match. On days with no sales ("Rain kept the crowd home: 9 people came, 9 served") the cash fell by $3.35, and the headline gives no money figure at all.

**Pace (calls per day)**
- Skipped day: preview (1 to 3), commit, open, skip, next = about 5 to 7 calls.
- Watched day: commit, open, step x3, next = 7 or so. Stepping showed arrivals per block, but I rarely saw anything I could act on mid-day, since the plan is locked once open.
- Both full weeks took roughly 100 tool calls in total.

## Honest limits
I'm an AI agent. I can't judge fun, tension, or how the screen looks, and I couldn't open the BMP screenshots (my viewer doesn't support them). The 6 files in `docs/festival/shots/` were chosen by their position in the sequence (new week, planning, open, mid-run, report, final), and I have not checked what each shows. I played two seeds and one festival booking, so my festival conclusions come from a single sample. I never tried the Station or the cooler. I can judge rule consistency, error text, whether the reports change my next decision, and whether the numbers add up.
