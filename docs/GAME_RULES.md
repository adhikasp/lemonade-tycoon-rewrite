# Game rules & calibration

The rules that the rewrite actually implements, with notes on how each was pinned to the original. Numbers marked **(measured)** come from the 2002 game; **(calibrated)** were tuned so the rewrite reproduces the measured day-1 numbers and stays playable.

## Starting a career

- 3 slots. A new company starts with **$50 cash**, **24 lemons, 24 sugar, 50 ice, 75 cups**, recipe **4 lemons / 2 sugar / 2 ice**, price **$1.00**, Suburbs, day 1, sunny 25 °C, satisfaction 70, popularity 60.

## Supplies

| Ingredient | Cap | Unit cost | Packs (qty = price) |
|---|---|---|---|
| Lemons | 96 | $0.20 | 12 = 4.80 · 24 = 7.20 · 48 = 9.60 |
| Sugar | 96 | $0.35 | 12 = 4.80 · 20 = 7.00 · 50 = 15.00 |
| Ice | 500 | $0.015 | 50 = 1.00 · 200 = 3.00 · 500 = 5.00 |
| Cups | 200 | $0.02 | 75 = 1.00 · 225 = 2.35 · 400 = 3.75 |

Names, caps, pack sizes and prices are **measured**. Buying is instant (no confirmation dialog); a pack is disabled if it would overflow the cap or you can't afford it. Unit costs are the valuation used for "stock used"/"stock lost" (lemon $0.20 = 4.80/24, sugar $0.35 = 7.00/20, ice $0.015 = 3.00/200 **(measured)**; cups $0.02 calibrated from the original's stock-used figure).

## Recipe

- Per pitcher: **lemons 1–10, sugar 0–10, ice 0–10**.
- `cups per pitcher = round(lemons × (1 + lemonYieldBonus) + 2 × (sugar + ice))` — the base formula `lemons + 2(sugar + ice)` is **measured** (4/2/2 → 12; +2 ice → 16). The juicer bonuses are rewrite additions.
- `cost per cup = (lemons·0.20 + sugar·0.35 + ice·0.015·(1−iceSave) + cupsPerPitcher·0.02) / cupsPerPitcher`.
- **Taste (0–1)**, used by demand and satisfaction:
  - ideal sugar = `0.5 × lemons` (balanced 4/2/2 scores 1.0);
  - ideal ice = `0.5 × lemons × clamp((temp − 18)/14, 0, 1)` (hotter days want more ice);
  - `taste = 0.45 + 0.30·exp(−0.35·|sugar−idealSugar|) + 0.25·exp(−0.40·|ice−idealIce|) + qualityBonus` (Miracle 9000 +0.03, Classic Stand +0.03, Castle Stand +0.08).
- Stars 1–5 are derived from taste.

## Weather

- Temperature: random walk of ±4.5 °C around yesterday, clamped **10–40 °C** (**measured** range), slight pull-down when above 32.
- Weather drawn from Sunny / Hot / Cloudy / Rainy with weights 25 / 20 (only 4 when temp < 26) / 30 / 25. Tomorrow's forecast is rolled the day before and shown to the player.

## Demand

```
customers ≈ 12.0 × traffic × weatherMul × tempMul × priceMul × satisfactionMul × tasteMul × upgradesMul × jitter
```

- `weatherMul`: Sunny 1.05, Hot 1.20, Cloudy 0.85, Rainy 0.50 **(calibrated)**.
- `tempMul`: 0.45 at ≤10 °C rising to 1.05 at 26 °C, 1.35 at 32 °C, 1.55 at 40 °C **(calibrated)**.
- `priceMul = exp(−2.2 × (price − 1.00))` — $1.00 baseline **(calibrated)**.
- `satisfactionMul = 0.45 + satisfaction/127` (70% → 1.0) **(calibrated)**.
- `tasteMul = 0.65 + 0.5 × taste` **(calibrated)**.
- `upgradesMul = 1 + Σ demand bonuses` (additive): Miracle 9000 +0.10, Classic Stand +0.10, High-Five Sound System +0.15, Lemon Stand +0.15, Bright Lights +0.20, Take2 +0.05, Castle Stand +1.00, Simon The Lemon +0.10, marketing +0 / 0.12 / 0.28 / 0.50.
- Jitter each day ×0.92–1.08.
- Calibration point: Suburbs, Sunny 25 °C, $1.00, 4/2/2, satisfaction 70 → ≈ 14–15 customers, matching the original's 12 sold + 2 missed.

## Service, misses, stock

- `missRate = clamp(0.14 − Σ reductions + jitter(−0.02…+0.04), 0.02, 0.50)`; reductions: EZserve Cash Register 0.06, Take2 0.05, Martine 0.08.
- `sold = min(customers − missed, producibleCups)`; customers turned away add to missed.
- `producibleCups`: whole pitchers limited by lemons/sugar/ice (ice use reduced by Ice-O-Matic 25%) and cups.
- Consumption is proportional to cups sold (fractional batches rounded), cups come from inventory.
- **Melt**: leftover ice loses `meltFrac` overnight: 100% base (original measured ≈ 90%; rewrite uses 100%), 50% with ShadeMaker 3000 Canopy, 75% kept with Mr. Fridge, 0 with both. `meltedIce` is reported as "N ice cubes melted" and valued at $0.015.
- High Output Automatic Ice Maker adds 100 free ice every morning (capped).

## Money

- `revenue = sold × price`; `stockUsed` = consumed ingredients at unit cost; `stockLost` = melted ice value; `rent = location rent`; `wages = Σ hired staff`; `marketing = tier cost`.
- `earnings = revenue − stockUsed − stockLost − rent − wages − marketing`.
- Cash is updated immediately; if **cash < 0** after the results screen the next morning shows **BANKRUPTCY**.

## Locations

| Location | Rent/day (measured) | Traffic (calibrated) |
|---|---|---|
| Suburbs | 0 | 1.00 |
| Park | 10 | 1.80 |
| Downtown | 30 | 3.80 |
| Train Station | 30 | 3.60 |
| Beach | 40 | 4.60 |
| Mall | 50 | 5.60 |
| Marina | 50 | 5.20 |
| Old Square | 100 | 10.00 |
| Magic Gardens | 100 | 9.50 |
| Hexa-Stad | 150 | 15.00 |

You can move to a location only if current cash covers its first day's rent. Traffic multipliers are calibrated so that at ~$1.00/cup each location earns a profit over rent on a normal day, and high-rent locations need real volume (stock caps will bind).

## Upgrades

| # | Name | Price (measured) | Effect in rewrite (calibrated) |
|---|---|---|---|
| 0 | High Output Citrus Juicer | 49.99 | +25% cups per lemon |
| 1 | ShadeMaker 3000 Canopy | 129.99 | leftover ice melts 50% less |
| 2 | Miracle 9000 Power Juicer | 149.99 | +10% demand, +0.03 taste |
| 3 | EZserve Cash Register | 249.99 | miss rate −0.06 |
| 4 | Mr. Fridge | 249.99 | keeps 75% of leftover ice |
| 5 | Ice-O-Matic Ice Dispenser | 399.99 | uses 25% less ice |
| 6 | Classic Stand | 449.99 | +10% demand, +0.03 taste |
| 7 | High-Five Sound System | 799.99 | +15% demand |
| 8 | Lemon Stand | 999.99 | +15% demand |
| 9 | Bright Lights Neon System | 1249.99 | +20% demand |
| 10 | Take2 Lemonade Dispenser | 1599.99 | miss rate −0.05, +5% demand |
| 11 | High Output Automatic Ice Maker | 2099.99 | +100 free ice each morning |
| 12 | Castle Stand | 9999.99 | +100% demand, +0.08 taste |

## Staff (measured names & wages; effects calibrated)

- **Martine the Cashier** — $60/day, miss rate −0.08.
- **Simon The Lemon** — $80/day, +10% demand.

## Satisfaction & popularity

- Target satisfaction: `100 × (0.50·taste + 0.30·serveRatio + 0.20·(1 − pricePenalty))` with `pricePenalty = max(0, price−1)·0.55 − max(0, 1−price)·0.20`, clamped 0–1, plus ±3 jitter.
- `satisfaction += 0.5 × (target − satisfaction)` daily; `popularity = 0.8·popularity + 0.2·satisfaction` each morning.
- Calibration: 4/2/2 at $1.00, Sunny 25 °C, 2 of 15 missed → 80% satisfaction in the rewrite vs 85% measured in the original.

## Save format

Plain text `lt-native-save 1`: company, day, cash, location, price, recipe, inventory, marketing, satisfaction, popularity, best profit, today's weather/temp, tomorrow's forecast, lifetime totals, RNG state, owned upgrades, staff, and up to 60 `DayResult` rows (ending with cash-after for the ledger).
