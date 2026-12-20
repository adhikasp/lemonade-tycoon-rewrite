#include "festival.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>

namespace lt::fest {
namespace {

enum Channel { chForecast = 1, chWeather = 2, chArrivals = 3, chCustomer = 10 };   // chCustomer + block

Err err(std::string code, std::string message) { return Err{std::move(code), std::move(message)}; }
std::unexpected<Err> fail(std::string code, std::string message) { return std::unexpected(err(std::move(code), std::move(message))); }

uint64_t splitmix(uint64_t x) {
    x += 0x9E3779B97F4A7C15ULL;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
    return x ^ (x >> 31);
}

std::string money(int cents) {
    char b[32];
    std::snprintf(b, sizeof b, "%s$%d.%02d", cents < 0 ? "-" : "", std::abs(cents) / 100, std::abs(cents) % 100);
    return b;
}

int ceilDiv(int a, int b) { return (a + b - 1) / b; }

// Public forecast: drawn only from the "forecast" channel.
struct Fc { int center, rain; };
Fc forecastRaw(const Config& c, uint64_t seed, int day) {
    int center = 18 + static_cast<int>(unit(seed, day, 0, chForecast, 0) * 14.0);
    int rain = c.rainChanceBasePct + static_cast<int>((unit(seed, day, 0, chForecast, 1) - 0.5) * 50.0);
    rain = std::clamp(rain / 5 * 5, 5, 75);
    return {center, rain};
}

// Realized weather is drawn around the public forecast from a separate channel.
void realizeWeather(const Config& c, State& s) {
    Fc f = forecastRaw(c, s.seed, s.day);
    double u = unit(s.seed, s.day, 0, chWeather, 0), v = unit(s.seed, s.day, 0, chWeather, 1);
    int temp = f.center + static_cast<int>(std::lround((unit(s.seed, s.day, 0, chWeather, 2) - 0.5) * 6.0));
    if (u * 100.0 < f.rain) { s.weather = Rainy; temp -= 3; }
    else if (v < 0.35) { s.weather = Cloudy; temp -= 1; }
    else s.weather = Sunny;
    s.tempC = temp;
    s.weatherKnown = true;
}

bool finaleToday(const Config& c, const State& s) { return s.day == c.festivalDay && s.festival == FestivalStatus::Booked; }
bool finaleCommitted(const Config& c, const State& s) { return s.today.festival && s.day == c.festivalDay; }

int rentFor(const Config& c, int loc, bool finale) { return finale ? 0 : c.loc[loc].rentCents; }

int minViableCents(const Config& c) { return c.unitCents[0] + c.unitCents[1] + c.unitCents[3]; }

int capacityFor(const Config& c, const State& s, int loc, int block) {
    int cap = c.loc[loc].capacity[block];
    if (s.service && block == Rush) cap += c.serviceRushCapacity;
    return cap;
}

BlockResult resolveBlock(const Config& c, State& s, int b) {
    const LocationDef& L = c.loc[s.plan.location];
    const bool finale = finaleCommitted(c, s);
    BlockResult r;
    r.capacity = capacityFor(c, s, s.plan.location, b);

    int wpct = L.weatherPct[s.weather];
    if (finale && s.weather == Rainy) wpct = c.festivalRainPct;
    double mean = L.arrivals[b] * wpct / 100.0;
    mean *= 1.0 + L.trustWeightPct / 100.0 * (s.trust - 50) / 50.0;
    if (finale) mean *= (b == Morning ? 1.4 : c.festivalArrivalPct / 100.0);
    double swing = 1.0 + L.variancePct / 100.0 * (2.0 * unit(s.seed, s.day, s.plan.location, chArrivals, b) - 1.0);
    r.arrivals = std::clamp(static_cast<int>(std::lround(mean * swing)), 0, 120);

    const int quality = qualityPct(c, s.plan.recipe, s.tempC);
    const double value = (60.0 + quality * 0.5 + (s.tempC - 24)) / 100.0;
    const double ref = L.refPriceCents * (finale ? c.festivalRefPct / 100.0 : 1.0);
    const int avail = cupsPossible(s.stock, s.plan.recipe);
    for (int i = 0; i < r.arrivals; ++i) {
        double w = ref * (0.55 + 0.9 * unit(s.seed, s.day, s.plan.location, chCustomer + b, i)) * value;
        if (w < s.plan.priceCents) ++r.lostPrice;
        else if (r.served >= r.capacity) ++r.lostCapacity;
        else if (r.served >= avail) ++r.lostStock;
        else ++r.served;
    }
    r.revenueCents = r.served * s.plan.priceCents;

    const auto& rc = s.plan.recipe;
    int used[nInputs] = {ceilDiv(r.served * rc[0], cupsPerPitcher), ceilDiv(r.served * rc[1], cupsPerPitcher),
                         ceilDiv(r.served * rc[2], cupsPerPitcher), r.served};
    for (int k = 0; k < nInputs; ++k) {
        s.stock[k] -= used[k];
        s.today.stockCostUsed += used[k] * c.unitCents[k];
    }
    return r;
}

std::string headline(const Config& c, const DayLedger& d) {
    int served = std::max(d.served, 1);
    int margin = std::max(0, d.revenue / served - (d.stockCostUsed / served));
    int capLoss = d.lostCapacity * margin, stockLoss = d.lostStock * margin, priceLoss = d.lostPrice * margin / 2;
    char b[200];
    if (d.weather == Rainy && d.arrivals < 14)
        std::snprintf(b, sizeof b, "Rain kept the crowd home: %d people came, %d served.", d.arrivals, d.served);
    else if (capLoss >= stockLoss && capLoss >= priceLoss && d.lostCapacity >= 3)
        std::snprintf(b, sizeof b, "The line overflowed: %d customers left, about %s of sales.", d.lostCapacity, money(capLoss).c_str());
    else if (stockLoss >= priceLoss && d.lostStock >= 3)
        std::snprintf(b, sizeof b, "You ran short of stock: %d customers left, about %s of sales.", d.lostStock, money(stockLoss).c_str());
    else if (d.lostPrice > d.served && d.lostPrice >= 4)
        std::snprintf(b, sizeof b, "Price scared people off: %d walked away, %d bought.", d.lostPrice, d.served);
    else
        std::snprintf(b, sizeof b, "A steady day: %d served, %s after ingredients used and fees (cash also reflects what you bought).", d.served,
                      money(d.revenue - d.stockCostUsed - d.rent - d.permit - d.eventFee).c_str());
    (void)c;
    return b;
}

void settle(const Config& c, State& s) {
    DayLedger& d = s.today;
    d.arrivals = d.served = d.lostPrice = d.lostCapacity = d.lostStock = d.revenue = 0;
    for (const BlockResult& r : d.block) {
        d.arrivals += r.arrivals; d.served += r.served; d.lostPrice += r.lostPrice;
        d.lostCapacity += r.lostCapacity; d.lostStock += r.lostStock; d.revenue += r.revenueCents;
    }
    s.cash += d.revenue;
    s.totalServed += d.served;

    // Overnight: ice melts, lemons spoil. Both are waste at cost.
    int icePct = s.cooler ? c.iceLossCoolerPct : c.iceLossPct;
    int iceLost = ceilDiv(s.stock[2] * icePct, 100), lemonLost = ceilDiv(s.stock[0] * c.lemonSpoilPct, 100);
    s.stock[2] -= iceLost; s.stock[0] -= lemonLost;
    d.wasteCents = iceLost * c.unitCents[2] + lemonLost * c.unitCents[0];

    int happy = d.qualityPct >= 70 ? d.served : d.served / 2;
    int delta = std::min(6, happy / 3) - std::min(6, (d.lostStock + d.lostCapacity) / 4);
    if (d.priceCents > c.loc[d.location].refPriceCents * 13 / 10) delta -= 2;
    s.trust = std::clamp(s.trust + delta, 0, 100);
    d.trustEnd = s.trust;
    d.cashEnd = s.cash;
    d.headline = headline(c, d);
    if (d.festival) s.festival = FestivalStatus::Used;
    if (s.day == c.festivalDay) {
        s.outcome = s.cash >= c.targetCents ? Outcome::Cleared : Outcome::Missed;
    }
    s.history.push_back(d);
    s.phase = Phase::Report;
}

}  // namespace

// ---- RNG ------------------------------------------------------------------------
uint64_t keyed(uint64_t seed, int day, int loc, int channel, uint64_t index) {
    uint64_t h = splitmix(seed ^ 0xA5A5A5A55A5A5A5AULL);
    h = splitmix(h ^ (static_cast<uint64_t>(day) * 0x100000001B3ULL));
    h = splitmix(h ^ (static_cast<uint64_t>(loc + 1) * 0x9E3779B1ULL));
    h = splitmix(h ^ (static_cast<uint64_t>(channel) * 0xC2B2AE3D27D4EB4FULL));
    return splitmix(h ^ (index * 0x165667B19E3779F9ULL));
}
double unit(uint64_t seed, int day, int loc, int channel, uint64_t index) {
    return static_cast<double>(keyed(seed, day, loc, channel, index) >> 11) * (1.0 / 9007199254740992.0);
}

// ---- configuration ----------------------------------------------------------------
Config defaultConfig() { return {}; }

Result<> validate(const Config& c) {
    if (c.version != scenarioVersion) return fail("unsupported_version", "scenario version mismatch");
    if (c.startCashCents <= 0 || c.targetCents <= c.startCashCents) return fail("bad_config", "target must exceed start cash");
    if (c.minPriceCents <= 0 || c.maxPriceCents < c.minPriceCents || c.priceStepCents <= 0) return fail("bad_config", "price bounds");
    if (c.festivalOpensDay < 1 || c.festivalCutoffDay < c.festivalOpensDay || c.festivalCutoffDay >= c.festivalDay || c.festivalDay != days)
        return fail("bad_config", "festival calendar must end on the final day, cutoff before it");
    for (int k = 0; k < nInputs; ++k)
        if (c.unitCents[k] <= 0 || c.stockCap[k] <= 0) return fail("bad_config", "unit cost and stock cap must be positive");
    for (const LocationDef& l : c.loc) {
        if (l.rentCents < 0 || l.refPriceCents <= 0 || l.variancePct < 0 || l.variancePct > 90) return fail("bad_config", "location fields");
        for (int b = 0; b < nBlocks; ++b)
            if (l.arrivals[b] < 0 || l.arrivals[b] > 100 || l.capacity[b] <= 0) return fail("bad_config", "block fields");
    }
    return {};
}

Result<> applyOverride(Config& c, std::string_view key, int value) {
    struct Row { std::string_view name; int* field; };
    const Row rows[] = {
        {"start_cash", &c.startCashCents}, {"target", &c.targetCents}, {"start_trust", &c.startTrust},
        {"cooler_cents", &c.coolerCents}, {"service_cents", &c.serviceCents}, {"service_rush_capacity", &c.serviceRushCapacity},
        {"ice_loss", &c.iceLossPct}, {"ice_loss_cooler", &c.iceLossCoolerPct}, {"lemon_spoil", &c.lemonSpoilPct},
        {"festival_permit", &c.festivalPermitCents}, {"festival_fee", &c.festivalFeeCents},
        {"festival_cutoff_day", &c.festivalCutoffDay}, {"festival_arrival_pct", &c.festivalArrivalPct},
        {"festival_ref_pct", &c.festivalRefPct}, {"festival_rain_pct", &c.festivalRainPct},
        {"festival_trust", &c.festivalTrustNeeded}, {"festival_served", &c.festivalServedNeeded},
        {"rain_chance", &c.rainChanceBasePct},
        {"lemon_cents", &c.unitCents[0]}, {"sugar_cents", &c.unitCents[1]}, {"ice_cents", &c.unitCents[2]}, {"cup_cents", &c.unitCents[3]},
        {"suburbs_rent", &c.loc[0].rentCents}, {"station_rent", &c.loc[1].rentCents}, {"park_rent", &c.loc[2].rentCents},
        {"suburbs_ref", &c.loc[0].refPriceCents}, {"station_ref", &c.loc[1].refPriceCents}, {"park_ref", &c.loc[2].refPriceCents},
        {"suburbs_morning", &c.loc[0].arrivals[0]}, {"suburbs_rush", &c.loc[0].arrivals[1]}, {"suburbs_late", &c.loc[0].arrivals[2]},
        {"station_morning", &c.loc[1].arrivals[0]}, {"station_rush", &c.loc[1].arrivals[1]}, {"station_late", &c.loc[1].arrivals[2]},
        {"park_morning", &c.loc[2].arrivals[0]}, {"park_rush", &c.loc[2].arrivals[1]}, {"park_late", &c.loc[2].arrivals[2]},
        {"station_rush_capacity", &c.loc[1].capacity[1]}, {"suburbs_rush_capacity", &c.loc[0].capacity[1]},
        {"park_rain_pct", &c.loc[2].weatherPct[2]},
    };
    for (const Row& r : rows)
        if (r.name == key) { *r.field = value; return validate(c); }
    return fail("unknown_key", "unknown config key");
}

std::string describe(const Config& c) {
    std::ostringstream o;
    o << "scenario_version " << c.version << "\nstart_cash " << money(c.startCashCents) << "  target " << money(c.targetCents) << "\n";
    o << "unit_cost lemon " << money(c.unitCents[0]) << " sugar " << money(c.unitCents[1]) << " ice " << money(c.unitCents[2])
      << " cup " << money(c.unitCents[3]) << "; stock caps " << c.stockCap[0] << "/" << c.stockCap[1] << "/" << c.stockCap[2] << "/" << c.stockCap[3] << "\n";
    o << "price " << money(c.minPriceCents) << ".." << money(c.maxPriceCents) << " step " << money(c.priceStepCents) << "\n";
    o << "cooler " << money(c.coolerCents) << " (ice loss " << c.iceLossPct << "% -> " << c.iceLossCoolerPct << "%); service "
      << money(c.serviceCents) << " (+" << c.serviceRushCapacity << " rush capacity)\n";
    o << "festival permit " << money(c.festivalPermitCents) << " + event fee " << money(c.festivalFeeCents) << ", book days "
      << c.festivalOpensDay << ".." << c.festivalCutoffDay << ", finale day " << c.festivalDay << ", needs trust >= "
      << c.festivalTrustNeeded << " and " << c.festivalServedNeeded << " cups served\n";
    for (const LocationDef& l : c.loc) {
        o << l.name << ": rent " << money(l.rentCents) << " ref " << money(l.refPriceCents) << " arrivals "
          << l.arrivals[0] << "/" << l.arrivals[1] << "/" << l.arrivals[2] << " capacity " << l.capacity[0] << "/" << l.capacity[1]
          << "/" << l.capacity[2] << " weather% " << l.weatherPct[0] << "/" << l.weatherPct[1] << "/" << l.weatherPct[2]
          << " variance " << l.variancePct << "% trust-weight " << l.trustWeightPct << "%\n";
    }
    return o.str();
}

// ---- queries ----------------------------------------------------------------------
State newGame(const Config& c, uint64_t seed) {
    State s;
    s.seed = seed;
    s.cash = c.startCashCents;
    s.trust = c.startTrust;
    return s;
}

Forecast forecast(const Config& c, const State& s) {
    Fc f = forecastRaw(c, s.seed, s.day);
    Forecast out;
    out.day = s.day;
    out.tempLo = f.center - 3;
    out.tempHi = f.center + 3;
    out.rainPct = f.rain;
    char b[96];
    std::snprintf(b, sizeof b, "%d-%d C, %d%% chance of rain", out.tempLo, out.tempHi, out.rainPct);
    out.text = b;
    return out;
}

int qualityPct(const Config& c, const std::array<int, 3>& r, int tempC) {
    (void)c;
    int idealIce = std::clamp((tempC - 12) / 4, 0, 8);
    int q = 100 - 12 * std::abs(r[0] - 3) - 10 * std::abs(r[1] - 2) - 8 * std::abs(r[2] - idealIce);
    return std::clamp(q, 30, 100);
}

int unitIngredientCents(const Config& c, const std::array<int, 3>& r) {
    return (r[0] * c.unitCents[0] + r[1] * c.unitCents[1] + r[2] * c.unitCents[2]) / cupsPerPitcher + c.unitCents[3];
}

int cupsPossible(const std::array<int, nInputs>& st, const std::array<int, 3>& r) {
    int n = st[3];
    if (r[0] > 0) n = std::min(n, st[0] * cupsPerPitcher / r[0]);
    if (r[1] > 0) n = std::min(n, st[1] * cupsPerPitcher / r[1]);
    if (r[2] > 0) n = std::min(n, st[2] * cupsPerPitcher / r[2]);
    return std::max(n, 0);
}

int stockValueCents(const Config& c, const std::array<int, nInputs>& st) {
    int v = 0;
    for (int k = 0; k < nInputs; ++k) v += st[k] * c.unitCents[k];
    return v;
}

FestivalStatus festivalStatusNow(const Config& c, const State& s) {
    if (s.festival != FestivalStatus::Locked && s.festival != FestivalStatus::Available) return s.festival;
    if (s.day > c.festivalCutoffDay) return FestivalStatus::Missed;
    if (s.day < c.festivalOpensDay) return FestivalStatus::Locked;
    if (s.trust >= c.festivalTrustNeeded && s.totalServed >= c.festivalServedNeeded) return FestivalStatus::Available;
    return FestivalStatus::Locked;
}

std::string festivalReason(const Config& c, const State& s) {
    char b[200];
    switch (festivalStatusNow(c, s)) {
        case FestivalStatus::Available:
            std::snprintf(b, sizeof b, "Open to book until day %d: permit %s now, %s on day %d.", c.festivalCutoffDay,
                          money(c.festivalPermitCents).c_str(), money(c.festivalFeeCents).c_str(), c.festivalDay);
            return b;
        case FestivalStatus::Booked:
            std::snprintf(b, sizeof b, "Booked. Day %d is the finale at the Park; the permit is not refundable.", c.festivalDay);
            return b;
        case FestivalStatus::Declined: return "You passed on the festival. Day 7 is a normal day.";
        case FestivalStatus::Used: return "Festival finale played.";
        case FestivalStatus::Missed:
            return s.day > c.festivalCutoffDay && s.festival != FestivalStatus::Missed
                       ? "Booking closed without a permit. Day 7 is a normal day."
                       : "The booking window closed. Day 7 is a normal day.";
        case FestivalStatus::Locked: break;
    }
    if (s.day < c.festivalOpensDay) {
        std::snprintf(b, sizeof b, "Bookings open on day %d (cutoff day %d).", c.festivalOpensDay, c.festivalCutoffDay);
        return b;
    }
    std::snprintf(b, sizeof b, "Locked: trust %d/%d and %d/%d cups served needed by day %d.", s.trust, c.festivalTrustNeeded,
                  s.totalServed, c.festivalServedNeeded, c.festivalCutoffDay);
    return b;
}

bool locationLocked(const Config& c, const State& s, int loc, std::string* why) {
    if (loc < 0 || loc >= nLocs) { if (why) *why = "No such location."; return true; }
    if (finaleToday(c, s) && loc != Park) {
        if (why) *why = "The booked festival finale is at the Park (forfeit it to play elsewhere).";
        return true;
    }
    return false;
}

bool bankrupt(const Config& c, const State& s) {
    return s.cash < minViableCents(c) && cupsPossible(s.stock, {1, 1, 0}) == 0;
}

Plan defaultPlan(const Config& c, const State& s) {
    Plan p;
    p.location = finaleToday(c, s) ? Park : Suburbs;
    p.priceCents = c.loc[p.location].refPriceCents / c.priceStepCents * c.priceStepCents;
    return p;
}

Result<CostBreakdown> preview(const Config& c, const State& s, const Plan& p) {
    if (s.phase != Phase::Planning) return fail("wrong_phase", "plans can only be drafted while planning");
    if (p.location < 0 || p.location >= nLocs) return fail("bad_location", "unknown location");
    std::string why;
    if (locationLocked(c, s, p.location, &why) && !p.declineFestival) return fail("location_locked", why);
    for (int k = 0; k < nInputs; ++k) {
        if (p.buy[k] < 0) return fail("bad_quantity", "quantities cannot be negative");
        if (s.stock[k] + p.buy[k] > c.stockCap[k]) return fail("stock_cap", "storage is limited to " + std::to_string(c.stockCap[k]) + " of that item");
    }
    const int maxR[3] = {c.maxLemons, c.maxSugar, c.maxIce};
    for (int k = 0; k < 3; ++k)
        if (p.recipe[k] < (k == 2 ? 0 : 1) || p.recipe[k] > maxR[k]) return fail("bad_recipe", "recipe amount out of range");
    if (p.priceCents < c.minPriceCents || p.priceCents > c.maxPriceCents || p.priceCents % c.priceStepCents)
        return fail("bad_price", "price must be " + money(c.minPriceCents) + ".." + money(c.maxPriceCents) + " in " + money(c.priceStepCents) + " steps");
    if (p.buyCooler && s.cooler) return fail("already_owned", "cooler already owned");
    if (p.buyService && s.service) return fail("already_owned", "service upgrade already owned");
    if (p.bookFestival && p.declineFestival) return fail("bad_festival", "choose book or decline, not both");
    FestivalStatus fs = festivalStatusNow(c, s);
    if (p.bookFestival && fs != FestivalStatus::Available) return fail("festival_unavailable", festivalReason(c, s));
    if (p.declineFestival && fs != FestivalStatus::Available && fs != FestivalStatus::Locked &&
        !(fs == FestivalStatus::Booked && s.day == c.festivalDay))
        return fail("festival_unavailable", festivalReason(c, s));

    const bool finale = finaleToday(c, s) && !p.declineFestival;
    CostBreakdown cb;
    for (int k = 0; k < nInputs; ++k) cb.purchases += p.buy[k] * c.unitCents[k];
    cb.rent = rentFor(c, p.location, finale);
    cb.eventFee = finale ? c.festivalFeeCents : 0;
    cb.permit = p.bookFestival ? c.festivalPermitCents : 0;
    cb.upgrades = (p.buyCooler ? c.coolerCents : 0) + (p.buyService ? c.serviceCents : 0);
    cb.total = cb.purchases + cb.rent + cb.eventFee + cb.permit + cb.upgrades;
    cb.cashAfter = s.cash - cb.total;
    std::array<int, nInputs> st = s.stock;
    for (int k = 0; k < nInputs; ++k) st[k] += p.buy[k];
    cb.cupsPossible = cupsPossible(st, p.recipe);
    {
        static const char* const names[] = {"lemons", "sugar", "ice", "cups"};
        int idx = 3, best = st[3];
        for (int k = 0; k < 3; ++k)
            if (p.recipe[k] > 0 && st[k] * cupsPerPitcher / p.recipe[k] < best) { best = st[k] * cupsPerPitcher / p.recipe[k]; idx = k; }
        cb.limiting = names[idx];
    }
    Forecast f = forecast(c, s);
    cb.qualityPct = qualityPct(c, p.recipe, (f.tempLo + f.tempHi) / 2);
    cb.unitMarginCents = p.priceCents - unitIngredientCents(c, p.recipe);
    if (cb.cashAfter < 0)
        return fail("insufficient_cash", "this plan costs " + money(cb.total) + " but you have " + money(s.cash));
    return cb;
}

// ---- transitions ------------------------------------------------------------------
Result<> commit(const Config& c, State& s, const Plan& p) {
    auto cb = preview(c, s, p);
    if (!cb) return std::unexpected(cb.error());
    s.paid = *cb;
    s.plan = p;
    s.cash -= cb->total;
    for (int k = 0; k < nInputs; ++k) s.stock[k] += p.buy[k];
    if (p.buyCooler) s.cooler = true;
    if (p.buyService) s.service = true;
    s.prevFestival = s.festival;
    const bool finale = finaleToday(c, s) && !p.declineFestival;
    if (p.bookFestival) s.festival = FestivalStatus::Booked;
    if (p.declineFestival) s.festival = FestivalStatus::Declined;
    s.today = {};
    s.today.day = s.day;
    s.today.location = p.location;
    s.today.priceCents = p.priceCents;
    s.today.festival = finale;
    s.today.cashStart = s.cash + cb->total;
    s.today.purchases = cb->purchases; s.today.rent = cb->rent; s.today.permit = cb->permit;
    s.today.eventFee = cb->eventFee; s.today.upgrades = cb->upgrades;
    s.today.trustStart = s.trust;
    s.today.qualityPct = 0;
    s.weatherKnown = false;
    s.phase = Phase::Ready;
    ++s.revision;
    return {};
}

Result<> undo(const Config&, State& s) {
    if (s.phase != Phase::Ready) return fail("wrong_phase", "only a committed, unopened plan can be undone");
    s.cash += s.paid.total;
    for (int k = 0; k < nInputs; ++k) s.stock[k] -= s.plan.buy[k];
    if (s.plan.buyCooler) s.cooler = false;
    if (s.plan.buyService) s.service = false;
    s.festival = s.prevFestival;
    s.today = {};
    s.paid = {};
    s.phase = Phase::Planning;
    ++s.revision;
    return {};
}

Result<> open(const Config& c, State& s) {
    if (s.phase != Phase::Ready) return fail("wrong_phase", "commit a plan before opening");
    realizeWeather(c, s);
    s.today.weather = s.weather;
    s.today.tempC = s.tempC;
    s.today.qualityPct = qualityPct(c, s.plan.recipe, s.tempC);
    s.phase = Phase::Open;
    s.blocksDone = 0;
    ++s.revision;
    return {};
}

Result<BlockResult> step(const Config& c, State& s) {
    if (s.phase != Phase::Open) return fail("wrong_phase", "the stand is not open");
    BlockResult r = resolveBlock(c, s, s.blocksDone);
    s.today.block[s.blocksDone] = r;
    ++s.blocksDone;
    if (s.blocksDone == nBlocks) settle(c, s);
    ++s.revision;
    return r;
}

Result<> skip(const Config& c, State& s) {
    if (s.phase != Phase::Open) return fail("wrong_phase", "the stand is not open");
    const int before = s.revision;
    while (s.phase == Phase::Open) {
        auto r = step(c, s);
        if (!r) return std::unexpected(r.error());
    }
    s.revision = before + 1;  // one player action, one revision
    return {};
}

Result<> next(const Config& c, State& s) {
    if (s.phase != Phase::Report) return fail("wrong_phase", "no day report to close");
    if (s.day >= days) {
        s.phase = Phase::Finished;
        ++s.revision;
        return {};
    }
    ++s.day;
    s.blocksDone = 0;
    s.weatherKnown = false;
    s.today = {};
    s.paid = {};
    if (s.festival != FestivalStatus::Booked && s.festival != FestivalStatus::Declined && s.festival != FestivalStatus::Used &&
        s.festival != FestivalStatus::Missed && s.day > c.festivalCutoffDay)
        s.festival = FestivalStatus::Missed;
    if (bankrupt(c, s)) {
        s.outcome = Outcome::Bankrupt;
        s.phase = Phase::Finished;
    } else {
        s.phase = Phase::Planning;
    }
    ++s.revision;
    return {};
}

Result<> retire(const Config&, State& s) {
    if (s.phase == Phase::Finished) return fail("wrong_phase", "the week is over");
    s.outcome = Outcome::Missed;
    s.phase = Phase::Finished;
    ++s.revision;
    return {};
}

std::string_view phaseName(Phase p) {
    switch (p) {
        case Phase::Planning: return "planning";
        case Phase::Ready: return "ready";
        case Phase::Open: return "open";
        case Phase::Report: return "report";
        case Phase::Finished: return "finished";
    }
    return "?";
}
std::string_view outcomeName(Outcome o) {
    switch (o) {
        case Outcome::None: return "none";
        case Outcome::Cleared: return "cleared";
        case Outcome::Missed: return "missed";
        case Outcome::Bankrupt: return "bankrupt";
    }
    return "?";
}
std::string_view festivalName(FestivalStatus f) {
    switch (f) {
        case FestivalStatus::Locked: return "locked";
        case FestivalStatus::Available: return "available";
        case FestivalStatus::Booked: return "booked";
        case FestivalStatus::Declined: return "declined";
        case FestivalStatus::Missed: return "missed";
        case FestivalStatus::Used: return "played";
    }
    return "?";
}
std::string_view lossName(Loss l) {
    switch (l) {
        case Loss::Price: return "price";
        case Loss::Capacity: return "capacity";
        case Loss::Stock: return "stock";
    }
    return "?";
}
std::string_view weatherName(int w) { return w == Sunny ? "sunny" : w == Cloudy ? "cloudy" : "rain"; }

WeekReport weekReport(const Config& c, const State& s) {
    WeekReport r;
    r.finalCash = s.cash;
    r.target = c.targetCents;
    r.gap = c.targetCents - s.cash;
    int rev = 0, used = 0;
    for (const DayLedger& d : s.history) {
        r.totalServed += d.served; r.lostPrice += d.lostPrice; r.lostCapacity += d.lostCapacity; r.lostStock += d.lostStock;
        r.rentPaid += d.rent; r.purchases += d.purchases; r.fees += d.permit + d.eventFee; r.upgrades += d.upgrades;
        r.waste += d.wasteCents; rev += d.revenue; used += d.stockCostUsed;
    }
    int margin = r.totalServed ? std::max(0, (rev - used) / r.totalServed) : 0;
    r.lostMarginCapacityCents = r.lostCapacity * margin;
    r.lostMarginStockCents = r.lostStock * margin;
    char b[240];
    if (s.outcome == Outcome::Cleared) {
        std::snprintf(b, sizeof b, "Cleared: %s against a %s target.", money(s.cash).c_str(), money(c.targetCents).c_str());
    } else if (s.outcome == Outcome::Bankrupt) {
        std::snprintf(b, sizeof b, "Bankrupt: cash %s could not buy even one cup's ingredients.", money(s.cash).c_str());
    } else {
        std::snprintf(b, sizeof b, "Missed the target by %s (%s of %s).", money(r.gap).c_str(), money(s.cash).c_str(), money(c.targetCents).c_str());
    }
    r.verdict = b;
    if (r.lostCapacity + r.lostStock + r.lostPrice == 0) {
        r.cue = "Nobody left unserved this week.";
    } else if (r.lostMarginCapacityCents >= r.lostMarginStockCents && r.lostMarginCapacityCents > 0) {
        std::snprintf(b, sizeof b, "Estimate: %d customers left a full line, about %s more at your average margin (a rough guide, not a replay).",
                      r.lostCapacity, money(r.lostMarginCapacityCents).c_str());
        r.cue = b;
    } else if (r.lostMarginStockCents > 0) {
        std::snprintf(b, sizeof b, "Estimate: %d customers found nothing to buy, about %s more with deeper stock (a rough guide, not a replay).",
                      r.lostStock, money(r.lostMarginStockCents).c_str());
        r.cue = b;
    } else {
        std::snprintf(b, sizeof b, "%d customers walked away at your prices; a lower price would trade margin for volume.", r.lostPrice);
        r.cue = b;
    }
    return r;
}

// ---- persistence ------------------------------------------------------------------
namespace {

uint64_t fnv(std::string_view s) {
    uint64_t h = 1469598103934665603ULL;
    for (unsigned char ch : s) { h ^= ch; h *= 1099511628211ULL; }
    return h;
}

void putLedger(std::ostringstream& o, const char* tag, const DayLedger& d) {
    o << tag << ' ' << d.day << ' ' << d.location << ' ' << d.weather << ' ' << d.tempC << ' ' << d.priceCents << ' ' << d.festival
      << ' ' << d.cashStart << ' ' << d.revenue << ' ' << d.purchases << ' ' << d.rent << ' ' << d.permit << ' ' << d.eventFee << ' '
      << d.upgrades << ' ' << d.cashEnd << ' ' << d.wasteCents << ' ' << d.trustStart << ' ' << d.trustEnd << ' ' << d.qualityPct
      << ' ' << d.stockCostUsed;
    for (const BlockResult& b : d.block)
        o << ' ' << b.arrivals << ' ' << b.served << ' ' << b.lostPrice << ' ' << b.lostCapacity << ' ' << b.lostStock << ' '
          << b.revenueCents << ' ' << b.capacity;
    std::string h = d.headline;
    std::replace(h.begin(), h.end(), '\n', ' ');
    o << " | " << h << '\n';
}

bool getLedger(std::string_view line, DayLedger& d) {
    auto bar = line.find(" | ");
    if (bar == std::string_view::npos) return false;
    d.headline = std::string(line.substr(bar + 3));
    std::istringstream in{std::string(line.substr(0, bar))};
    int fest = 0;
    in >> d.day >> d.location >> d.weather >> d.tempC >> d.priceCents >> fest >> d.cashStart >> d.revenue >> d.purchases >> d.rent >> d.permit
       >> d.eventFee >> d.upgrades >> d.cashEnd >> d.wasteCents >> d.trustStart >> d.trustEnd >> d.qualityPct >> d.stockCostUsed;
    d.festival = fest != 0;
    for (BlockResult& b : d.block)
        in >> b.arrivals >> b.served >> b.lostPrice >> b.lostCapacity >> b.lostStock >> b.revenueCents >> b.capacity;
    if (!in) return false;
    for (const BlockResult& b : d.block) {
        d.arrivals += b.arrivals; d.served += b.served; d.lostPrice += b.lostPrice; d.lostCapacity += b.lostCapacity; d.lostStock += b.lostStock;
    }
    return true;
}

}  // namespace

std::string serialize(const State& s) {
    std::ostringstream o;
    o << "version " << s.version << "\nseed " << s.seed << "\nphase " << static_cast<int>(s.phase) << "\noutcome " << static_cast<int>(s.outcome)
      << "\nday " << s.day << "\nblocks " << s.blocksDone << "\nrevision " << s.revision << "\ncash " << s.cash << "\nstock";
    for (int v : s.stock) o << ' ' << v;
    o << "\nupgrades " << s.cooler << ' ' << s.service << "\ntrust " << s.trust << ' ' << s.totalServed << "\nfestival "
      << static_cast<int>(s.festival) << ' ' << static_cast<int>(s.prevFestival) << "\nplan " << s.plan.location;
    for (int v : s.plan.buy) o << ' ' << v;
    for (int v : s.plan.recipe) o << ' ' << v;
    o << ' ' << s.plan.priceCents << ' ' << s.plan.buyCooler << ' ' << s.plan.buyService << ' ' << s.plan.bookFestival << ' ' << s.plan.declineFestival
      << "\npaid " << s.paid.purchases << ' ' << s.paid.rent << ' ' << s.paid.permit << ' ' << s.paid.eventFee << ' ' << s.paid.upgrades << ' ' << s.paid.total
      << "\nweather " << s.weatherKnown << ' ' << s.weather << ' ' << s.tempC << '\n';
    putLedger(o, "today", s.today);
    for (const DayLedger& d : s.history) putLedger(o, "ledger", d);
    std::string body = o.str();
    return "lt-festival-save 1\n" + body + "checksum " + std::to_string(fnv(body)) + "\n";
}

Result<State> parse(const Config& c, std::string_view text) {
    constexpr std::string_view head = "lt-festival-save 1\n";
    if (!text.starts_with("lt-festival-save "))
        return fail("invalid", "not a Festival Week save");
    if (!text.starts_with(head)) return fail("unsupported_version", "unknown save version");
    auto cs = text.rfind("checksum ");
    if (cs == std::string_view::npos) return fail("invalid", "missing checksum");
    std::string_view body = text.substr(head.size(), cs - head.size());
    uint64_t want = 0;
    {
        std::string_view tail = text.substr(cs + 9);
        while (!tail.empty() && (tail.back() == '\n' || tail.back() == '\r')) tail.remove_suffix(1);
        auto rc = std::from_chars(tail.data(), tail.data() + tail.size(), want);
        if (rc.ec != std::errc{} || rc.ptr != tail.data() + tail.size()) return fail("invalid", "bad checksum field");
    }
    if (want != fnv(body)) return fail("invalid", "checksum mismatch (save is damaged)");

    State s;
    std::istringstream in{std::string(body)};
    std::string key, line;
    int ph = 0, oc = 0, fs = 0, pfs = 0, cool = 0, serv = 0, pl[4] = {};
    int wk = 0;
    bool sawToday = false;
    while (std::getline(in, line)) {
        std::istringstream ls(line);
        ls >> key;
        if (key == "version") ls >> s.version;
        else if (key == "seed") ls >> s.seed;
        else if (key == "phase") ls >> ph;
        else if (key == "outcome") ls >> oc;
        else if (key == "day") ls >> s.day;
        else if (key == "blocks") ls >> s.blocksDone;
        else if (key == "revision") ls >> s.revision;
        else if (key == "cash") ls >> s.cash;
        else if (key == "stock") { for (int& v : s.stock) ls >> v; }
        else if (key == "upgrades") { ls >> cool >> serv; s.cooler = cool; s.service = serv; }
        else if (key == "trust") ls >> s.trust >> s.totalServed;
        else if (key == "festival") ls >> fs >> pfs;
        else if (key == "plan") {
            ls >> s.plan.location;
            for (int& v : s.plan.buy) ls >> v;
            for (int& v : s.plan.recipe) ls >> v;
            ls >> s.plan.priceCents >> pl[0] >> pl[1] >> pl[2] >> pl[3];
            s.plan.buyCooler = pl[0]; s.plan.buyService = pl[1]; s.plan.bookFestival = pl[2]; s.plan.declineFestival = pl[3];
        } else if (key == "paid") ls >> s.paid.purchases >> s.paid.rent >> s.paid.permit >> s.paid.eventFee >> s.paid.upgrades >> s.paid.total;
        else if (key == "weather") { ls >> wk >> s.weather >> s.tempC; s.weatherKnown = wk; }
        else if (key == "today") { if (!getLedger(line.substr(6), s.today)) return fail("invalid", "bad day ledger"); sawToday = true; }
        else if (key == "ledger") { DayLedger d; if (!getLedger(line.substr(7), d)) return fail("invalid", "bad ledger row"); s.history.push_back(d); }
        else return fail("invalid", "unknown field: " + key);
        if (!ls && key != "today" && key != "ledger") return fail("invalid", "bad value for " + key);
    }
    if (!sawToday) return fail("invalid", "missing day ledger");
    if (s.version != c.version) return fail("unsupported_version", "save belongs to a different scenario version");
    if (ph < 0 || ph > 4 || oc < 0 || oc > 3 || fs < 0 || fs > 5 || pfs < 0 || pfs > 5) return fail("invalid", "enum out of range");
    s.phase = static_cast<Phase>(ph);
    s.outcome = static_cast<Outcome>(oc);
    s.festival = static_cast<FestivalStatus>(fs);
    s.prevFestival = static_cast<FestivalStatus>(pfs);
    if (s.day < 1 || s.day > days || s.blocksDone < 0 || s.blocksDone > nBlocks) return fail("invalid", "day or block out of range");
    if (s.phase == Phase::Open && s.blocksDone >= nBlocks) return fail("invalid", "open stand with every block done");
    if (s.phase == Phase::Report && s.blocksDone != nBlocks) return fail("invalid", "report before the last block");
    if ((s.phase == Phase::Planning || s.phase == Phase::Ready) && s.blocksDone != 0) return fail("invalid", "blocks done before opening");
    if (s.cash < 0 || s.cash > 10'000'000 || s.trust < 0 || s.trust > 100 || s.totalServed < 0) return fail("invalid", "cash, trust or counts out of range");
    for (int k = 0; k < nInputs; ++k)
        if (s.stock[k] < 0 || s.stock[k] > c.stockCap[k]) return fail("invalid", "stock out of range");
    if (s.plan.location < 0 || s.plan.location >= nLocs) return fail("invalid", "plan location");
    const int maxR[3] = {c.maxLemons, c.maxSugar, c.maxIce};
    for (int k = 0; k < 3; ++k)
        if (s.plan.recipe[k] < 0 || s.plan.recipe[k] > maxR[k]) return fail("invalid", "plan recipe");
    if (s.plan.priceCents < 0 || s.plan.priceCents > c.maxPriceCents) return fail("invalid", "plan price");
    for (int v : s.plan.buy) if (v < 0 || v > 1000) return fail("invalid", "plan quantities");
    if (s.weather < 0 || s.weather > 2 || s.tempC < -20 || s.tempC > 60) return fail("invalid", "weather");
    const std::size_t want_hist = static_cast<std::size_t>(s.day) - (s.phase == Phase::Report ? 0 : 1);
    if (s.phase != Phase::Finished && s.history.size() != want_hist) return fail("invalid", "history length does not match phase");
    if (s.history.size() > static_cast<std::size_t>(days)) return fail("invalid", "too many days");
    int prevEnd = c.startCashCents;
    for (std::size_t i = 0; i < s.history.size(); ++i) {
        const DayLedger& d = s.history[i];
        if (d.location < 0 || d.location >= nLocs || d.weather < 0 || d.weather > 2) return fail("invalid", "ledger enum");
        for (const BlockResult& b : d.block)
            if (b.arrivals != b.served + b.lostPrice + b.lostCapacity + b.lostStock || b.served < 0 || b.lostPrice < 0 || b.lostCapacity < 0 || b.lostStock < 0)
                return fail("invalid", "ledger customers do not add up");
        if (d.cashStart != prevEnd || d.cashStart + d.revenue - d.purchases - d.rent - d.permit - d.eventFee - d.upgrades != d.cashEnd)
            return fail("invalid", "ledger cash does not reconcile");
        prevEnd = d.cashEnd;
    }
    if (!s.history.empty() && s.phase != Phase::Open && s.phase != Phase::Ready && s.history.back().cashEnd != s.cash)
        return fail("invalid", "cash does not match last ledger row");
    if (s.phase == Phase::Finished && s.outcome == Outcome::None) return fail("invalid", "finished week without an outcome");
    return s;
}

std::string slotPath(const std::string& dir, int slot) {
    return (std::filesystem::path(dir) / ("festival-slot" + std::to_string(slot) + ".sav")).string();
}

Result<> saveSlot(const Config& c, const std::string& dir, int slot, const State& s) {
    if (slot < 1 || slot > 3) return fail("bad_slot", "slot must be 1..3");
    if (s.version != c.version) return fail("unsupported_version", "scenario version mismatch");
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    std::string path = slotPath(dir, slot), tmp = path + ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) return fail("io", "cannot write save");
        f << serialize(s);
        f.flush();
        if (!f) return fail("io", "write failed");
    }
    std::filesystem::rename(tmp, path, ec);
    if (ec) { std::filesystem::remove(tmp, ec); return fail("io", "cannot replace save"); }
    return {};
}

Result<State> loadSlot(const Config& c, const std::string& dir, int slot) {
    if (slot < 1 || slot > 3) return fail("bad_slot", "slot must be 1..3");
    std::ifstream f(slotPath(dir, slot), std::ios::binary);
    if (!f) return fail("io", "no saved week in this slot");
    std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (text.size() > 1 << 20) return fail("invalid", "save is too large");
    return parse(c, text);
}

}  // namespace lt::fest
