# Festival Week blind playtest (AI agent playtester)

Both runs were played only through the tool API. I did not read source, docs or git history. I could not view the BMP screenshots directly, so I converted a few to PNG with ImageMagick to look at them. Cash is in dollars here (the API uses cents). Target is $95.00, start is $50.00. "Plan" is lemons/sugar/ice per pitcher of 10 cups, plus what I bought. Loss columns are `lost_price / lost_stock / lost_capacity`.

## Run A: seed 101 — CLEARED, $109.41 vs $95.00

| Day | Location | Price | Plan (L/S/I per pitcher; buy L,S,I,cups) | Forecast text | Actual weather | Arrived / served | Losses (price/stock/cap) | Cash end |
|---|---|---|---|---|---|---|---|---|
| 1 | Suburbs | $1.00 | 3/2/3; 12,8,12,40 | 28-34 C, 45% chance of rain | sunny 32 C | 21 / 15 | 6 / 0 / 0 | $58.20 |
| 2 | Park | $0.75 | 3/2/1; 7,5,2,15 | 17-23 C, 15% chance of rain | cloudy 17 C | 31 / 18 | 13 / 0 / 0 | $65.45 |
| 3 | Suburbs, **booked finale** (permit $8) | $0.60 | 3/2/3; 5,2,9,8 | 25-31 C, 30% chance of rain | sunny 26 C | 27 / 25 | 0 / 2 / 0 | $70.07 |
| 4 | Suburbs | $0.65 | 3/2/3; 12,8,12,35 | 28-34 C, 10% chance of rain | sunny 32 C | 29 / 26 | 3 / 0 / 0 | $80.47 |
| 5 | Suburbs | $0.60 | 3/2/3; 10,6,11,26 | 27-33 C, 5% chance of rain | sunny 29 C | 29 / 25 | 4 / 0 / 0 | $90.26 |
| 6 | Suburbs | $0.55 | 3/2/1; 7,4,2,15 | 15-21 C, 45% chance of rain | sunny 17 C | 30 / 20 | 1 / **9** / 0 | $98.11 |
| 7 | Suburbs, **declined finale** | $0.55 | 3/2/2; 8,5,8,20 | 15-21 C, 10% chance of rain | sunny 17 C | 37 / 28 | 2 / 5 / 2 | $109.41 |

Per day, why I chose the plan and whether the previous report told me what to change:
1. Day 1: I had no information, so I took the free-rent Suburbs and 4 pitchers at a round $1.00. The report said "6 of 21 visitors left without a cup, mostly because the price turned people away", so it did tell me to cut the price.
2. Day 2: I wanted to test the Park (rent $3) and dropped to $0.75 on the price hint. Price losses were still 13 of 31, so the report's hint was right but too small a step. The Park was not clearly better.
3. Day 3: Price $0.60 gave zero price losses, and I ran out of stock (2 lost). The festival opened, and I booked it as a gamble. The report said "mostly because the price turned people away"; I cut the price further and under-bought slightly.
4. Day 4: Hot and dry, so I raised the price to $0.65 and bought more stock. The report from day 3 said I ran short, and I fixed it.
5. Day 5: I went back to $0.60 because $0.65 lost 3. This was a small gain.
6. Day 6: Forecast was cool with 45% rain, so I bought 1 ice per pitcher and 3 pitchers. Ice was the shortfall. The preview said `cups_possible: 30`, but only 20 were sold and 9 customers left. The report said "You ran short of stock: 9 customers left, about $3.33 of sales", which is correct, but it never said *which* ingredient ran out.
7. Day 7: Cash was $98.11, which is over target, so I declined the finale and took the safe path. I raised ice to 2 per pitcher but ran out of lemons (5 lost).

Outcome: `"verdict": "Cleared: $109.41 against a $95.00 target."`, `gap_cents: -1441`. `counterfactual_cue`: "Estimate: 16 customers found nothing to buy, about $7.36 more with deeper stock (a rough guide, not a replay)." The loss attribution was correct (`lost_stock 16`, `lost_price 29`, `lost_capacity 2`) and useful: it blames stock, which was my only avoidable mistake. It does not mention the finale I declined, so the verdict gives no answer to "was declining right?". The week total of `lost_price: 29` was bigger than the stock loss, but no cue suggests a lower price, so the cue looks only at stock.

## Run B: seed 202 — CLEARED, $98.40 vs $95.00

| Day | Location | Price | Plan (L/S/I per pitcher; buy L,S,I,cups) | Forecast text | Actual weather | Arrived / served | Losses (price/stock/cap) | Cash end |
|---|---|---|---|---|---|---|---|---|
| 1 | Station (rent $9) | $0.70 | 3/2/3; 18,12,18,60 | 24-30 C, 20% chance of rain | cloudy 25 C | 31 / 26 | 5 / 0 / 0 | $49.00 |
| 2 | Suburbs | $0.60 | 3/2/2; 5,3,5,6 | 21-27 C, 30% chance of rain | **rain** 21 C | 13 / 13 | 0 / 0 / 0 | $54.64 |
| 3 | Suburbs, **booked finale** (permit $8) | $0.60 | 3/2/3; 7,3,10,13 | 24-30 C, 25% chance of rain | cloudy 27 C | 21 / 18 | 3 / 0 / 0 | $54.11 |
| 4 | Suburbs | $0.55 | 3/2/2; 5,3,5,8 | 21-27 C, 15% chance of rain | sunny 25 C | 26 / 24 | 2 / 0 / 0 | $65.03 |
| 5 | Suburbs | $0.55 | 3/2/2; 12,8,10,34 | 22-28 C, 20% chance of rain | sunny 26 C | 29 / 27 | 2 / 0 / 0 | $73.54 |
| 6 | Suburbs | $0.55 | 3/2/2; 10,6,7,27 | 19-25 C, 25% chance of rain | sunny 20 C | 33 / 32 | 0 / 0 / 1 | $86.07 |
| 7 | **Park finale** (event fee $9) | $0.80 | 3/2/2; 17,11,12,52 | 16-22 C, 5% chance of rain | sunny 20 C | **82** / 38 | 16 / 0 / **28** | $98.40 |

Per day, why I chose the plan and whether the previous report told me what to change:
1. Day 1: I tested the Station (capacity-bound rush crowd) to see if the $9 rent pays. The Station had 20 rush arrivals vs about 9-12 in the Suburbs, but a net of -$1.00 vs +$8.20 in Run A. It did not pay off.
2. Day 2: I went back to the free Suburbs. The report said price losses were small at $0.70, so I dropped to $0.60. Rain cut arrivals to 13 and no price losses occurred. The 30% forecast was a reasonable warning, and I could not have avoided that loss.
3. Day 3: Trust was 56, so I booked the finale. The report did not say what the finale pays, and I booked blind. Cash fell slightly (-$0.53) because the $8 permit is a sunk cost.
4. Day 4: I dropped the price to $0.55, which cut price losses from 3 to 2 and raised net per day.
5. Day 5: Same plan with more stock after day 4's report showed everything was sold.
6. Day 6: Very smooth. I bought 27 cups and got 32 served, with one block hitting capacity.
7. Day 7: Cash was $86.07 against $95.00. A normal Suburbs day would have given about +$9 and I would have ended near $95-96, which was too close. I took the finale because it was the only route with real upside. The report: "The line overflowed: 28 customers left, about $17.64 of sales." Capacity limited me, not stock, and I did not buy the $3.50 service upgrade (it would have been a good idea).

Outcome: `"verdict": "Cleared: $98.40 against a $95.00 target."`, `gap_cents: -340`. `counterfactual_cue`: "Estimate: 29 customers left a full line, about $12.76 more at your average margin (a rough guide, not a replay)." That is accurate (`lost_capacity 29`, `lost_margin_capacity_cents 1276`), and it is the correct lesson: the service upgrade was the missing purchase. The cue does not name the upgrade, so a new player could read it as "nothing to do". It does not mention the price losses either (`lost_price 28`, which at the finale was 16 customers).

## Judgement

**Were decisions meaningful?** Partly.
- Price was the clearest decision. $1.00 lost 29% of arrivals (6 of 21), $0.75 at the Park lost 42%, $0.55-$0.60 lost about 0-13%. After the first two days the optimum was clear and it did not change much, so the price decision collapsed to "about $0.55-$0.60".
- Location: the Suburbs was the best by far on net per day, and I played it on 11 of 14 days. The Station was net negative at -$1.00 in my one test, and the Park (rent $3) gave no clear gain in one test (Run A day 2) except for the finale. If both lesser locations are dominated except for the finale, the location choice is not much of a choice. I tested each only once, so that is a weak claim.
- Stock: easy to under-buy. Both of my stock-outs came from my own arithmetic on ingredients, not from the game being unclear, but the preview number `cups_possible` is misleading (see below).
- Cooler ($4.00) was never worth buying in my play (ice cost is $0.05 per unit, so the savings are small); I never tested it, so this is a guess. The service upgrade ($3.50) looked useful only on the finale day, and I did not buy it.
- Dominant/useless options: declining the finale in Run A was clearly the right call at $98.11 cash, but the game cannot tell me that. The cooler looks marginal on cost alone.

**Festival finale gamble.** It is an interesting choice in principle: pay $8 permit on days 3-5 and a $9 fee on day 7 for a Park crowd of 82 arrivals (vs 33-37 for a normal Suburbs day at its best). The crowd is capacity-bound (14 per block without service), so the benefit depends on whether you bought the service upgrade. That is a real hidden interaction. However, I had to book on day 3 with no information on the crowd size, and the only text on offer was "Booked. Day 7 is the finale at the Park; the permit is not refundable." In Run B the finale produced +$12.33 net of its fee on that day (cash $86.07 -> $98.40) vs about +$9 for a normal day, so it added only about $3 more than the normal day, because only 38 of 82 were served. It would have been worth about $13 more with capacity. In Run A the game gave no counterfactual for the declined finale. So the gamble is real but the payoff is not communicated before booking.

**Pace.** About 5-6 calls per day when I used `festival_skip` (state read, preview optional, commit, open, skip, next), 8-9 when I used `festival_step` for each block. Each week is about 40 calls. A helper script was needed to track the revision number (skip adds 3 to the revision, step adds 1 per block, undo adds 1), which a human would not see.

### Confusing, misleading or broken behaviour

- **`cups_possible` over-promises.** Run A day 6 preview said `"cups_possible":30`, but ice ran out and only 20 were served; 9 left with "You ran short of stock: 9 customers left, about $3.33 of sales." Neither the preview nor the report says which ingredient limited the day. Ice at 1 per pitcher in a 17 C forecast was the problem. The day-6 preview also showed `quality_pct: 100`, so it did not signal risk.
- **Preview quality vs actual quality differ.** Run A day 1 preview: `"quality_pct":92`, actual day 1: `quality_pct: 84` (a 32 C day). The report shows the actual figure, but the preview gives a false sense of safety on hot days and the game never says why quality falls.
- **Headline "net" does not match cash.** Day 1 Run A: headline "A steady day: 15 served, $12.10 net of stock and fees." but cash went $50.00 -> $58.20 (+$8.20, revenue $15.00 less $6.80 purchases). Run A day 3: headline "$2.20 net of stock and fees" while the cash change was +$4.62 (permit $8 included in cash, ingredients $2.38). The headline seems to count only stock *used*, not stock bought. It is not defined anywhere, so the number looks wrong. This is the most misleading text I found.
- **Invalid location gives the wrong error.** `festival_preview` with `location:3`, `lemons:9`, `price_cents:103` returned `ERROR: Integer out of range: lemons`. It reported only the first bad field, not location or price. Fine, but it should list all. A `price_cents:103` on its own gave a clear `ERROR: bad_price: price must be $0.25..$3.00 in $0.05 steps`.
- **Unknown festival value is silently accepted.** `"festival":"maybe"` returned a normal preview with no error. The description says "none | book | decline" but nothing validates it.
- **`festival:"none"` on a booked finale means "attend".** It is OK but unclear. Trying to `book` again returns `ERROR: festival_unavailable: Booked. Day 7 is the finale at the Park; the permit is not refundable.` which is a clear message.
- **Stale guard works and has two messages.** A wrong revision gives `ERROR: stale: the state revision changed. Read festival_get_state.`; a wrong day gives `ERROR: stale: the day changed. Read festival_get_state.`. Both are clear. The revision jumps by 3 after `skip` and by 1 after each step, so the revision I get from `festival_skip`'s response is the right one but nothing says so; I got a stale error by guessing +1 (`festival_next` with revision 12 when it was 13).
- **Wrong-phase call.** `festival_open` while planning: `ERROR: wrong_phase: commit a plan before opening`. Clear.
- **Over the stock cap.** `buy_lemons:100, buy_sugar:100, buy_cups:100`: `ERROR: stock_cap: storage is limited to 40 of that item`. Clear, though the tool schema says max 100 per item, so the real limit (40) is only found by failing.
- **`festival_save`** after the week: `ERROR: Save during planning or at the day report.` Clear but it did not say the week was over.
- **`today.weather` is already present in the committed (ready) state:** `"weather":"sunny"` on day 1 before opening (it has `celsius: 0`). The tool description says weather is "never included before the day opens". It is probably a default placeholder, because real weather on day 3 in Run B was "cloudy". Still, it could be mistaken for a leak, and I did not rely on it.
- **Forecast vs weather:** the forecast is calibrated reasonably (rain % 30 gave rain once in Run B; 45% rain in Run A day 6 gave sun), and the temperature range was accurate to about 2 C. It is a useful but loose signal. Rain cut arrivals from about 21-26 to 13.
- **Undo** worked exactly: cash went 4320 -> 5000, but the revision still went up by 1 (2) which is fine and needed a refreshed number.

### What the reports told me
Each report gave "Missed over price / stand too busy / out of stock" with counts, a per-block breakdown (when watching), and a headline. That was enough to tune the price and the stock. It was not enough to tune ice vs lemons, and it did not tell me about the service upgrade or the Station economics.

## Honest limits
I am an AI agent. I did not feel fun, tension or boredom, and I could not judge theme, art or audio. I looked at the screenshots only as contact sheets: they show a retro green UI with clear day tabs, cost preview, per-block panels and a "Retry same seed / New seed / Exit" screen at the end. I did not test the UI controls by mouse or keyboard, only the tool API. I played two seeds once each, so claims like "Suburbs dominates" are from one test of each other location, with different weather, and could be noise. I did not try the cooler at all, and I used the service upgrade only in previews. I never lost a week, so I cannot say how the failure screen reads. I optimised from the numbers in the replies, which a human would not do as quickly or as coldly, so a human might find the first 2-3 days more confusing than I did.

## Screenshots (in docs/festival/shots/agent_)
- `m_0001.bmp` — day 1 planning screen (location cards, cost preview, forecast, tabs).
- `m_0006.bmp` — block-by-block play, morning block shown with arrivals / served / price / stock.
- `m_0008.bmp` — day 1 report (missed over price, money in/out, trust change).
- `m_0013.bmp` — festival "undecided" planning on day 3 with the permit text.
- `m_0066.bmp` — day 7 finale planning (Suburbs/Station locked, Park fee preview).
- `m_0072.bmp` — final week result with the counterfactual cue and Retry / New seed.
