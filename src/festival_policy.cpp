#include "festival_policy.h"

#include <algorithm>
#include <cmath>

namespace lt::fest {
namespace {

int idealIce(const Config& c, const State& s) {
    Forecast f = forecast(c, s);
    return std::clamp(((f.tempLo + f.tempHi) / 2 - 12) / 4, 0, c.maxIce);
}

double buyProbability(const Config& c, int loc, int price, int quality, int temp, bool finale) {
    double ref = c.loc[loc].refPriceCents * (finale ? c.festivalRefPct / 100.0 : 1.0);
    double value = (60.0 + quality * 0.5 + (temp - 24)) / 100.0;
    double u = (price / (ref * value) - 0.55) / 0.9;
    return std::clamp(1.0 - u, 0.0, 1.0);
}

// Buy just enough of each input to make `cups`, within caps and cash.
void stockFor(const Config& c, const State& s, Plan& p, int cups, int cashBudget) {
    const auto& r = p.recipe;
    int need[nInputs] = {(cups * r[0] + 9) / 10, (cups * r[1] + 9) / 10, (cups * r[2] + 9) / 10, cups};
    for (int k = 0; k < nInputs; ++k) {
        int have = s.stock[k];
        p.buy[k] = std::clamp(need[k] - have, 0, c.stockCap[k] - have);
    }
    auto cost = [&] { int t = 0; for (int k = 0; k < nInputs; ++k) t += p.buy[k] * c.unitCents[k]; return t; };
    while (cost() > cashBudget && cups > 0) {
        --cups;
        int n2[nInputs] = {(cups * r[0] + 9) / 10, (cups * r[1] + 9) / 10, (cups * r[2] + 9) / 10, cups};
        for (int k = 0; k < nInputs; ++k) p.buy[k] = std::clamp(n2[k] - s.stock[k], 0, c.stockCap[k] - s.stock[k]);
    }
}

Plan base(const Config& c, const State& s, int loc, int price) {
    Plan p = defaultPlan(c, s);
    p.location = loc;
    p.priceCents = std::clamp(price / c.priceStepCents * c.priceStepCents, c.minPriceCents, c.maxPriceCents);
    p.recipe = {3, 2, idealIce(c, s)};
    return p;
}

}  // namespace

std::string_view policyName(Policy p) {
    switch (p) {
        case Policy::SuburbMargin: return "suburb-margin";
        case Policy::StationThroughput: return "station-throughput";
        case Policy::FestivalBet: return "festival-bet";
        case Policy::Adaptive: return "adaptive";
        case Policy::Idle: return "idle";
    }
    return "?";
}

int expectedCups(const Config& c, const State& s, int loc, int price, bool finale, bool service) {
    Forecast f = forecast(c, s);
    const LocationDef& L = c.loc[loc];
    int temp = (f.tempLo + f.tempHi) / 2;
    int quality = qualityPct(c, {3, 2, std::clamp((temp - 12) / 4, 0, 8)}, temp);
    double rain = f.rainPct / 100.0;
    double wm = (1 - rain) * (0.65 * L.weatherPct[0] + 0.35 * L.weatherPct[1]) / 100.0 + rain * (finale ? c.festivalRainPct : L.weatherPct[2]) / 100.0;
    double trustMul = 1.0 + L.trustWeightPct / 100.0 * (s.trust - 50) / 50.0;
    double prob = buyProbability(c, loc, price, quality, temp, finale);
    double total = 0;
    for (int b = 0; b < nBlocks; ++b) {
        double arr = L.arrivals[b] * wm * trustMul * (finale ? (b == Morning ? 1.4 : c.festivalArrivalPct / 100.0) : 1.0);
        int cap = L.capacity[b] + ((service || s.service) && b == Rush ? c.serviceRushCapacity : 0);
        total += std::min(arr * prob, static_cast<double>(cap));
    }
    return static_cast<int>(std::lround(total));
}

namespace {

// Pick the price that maximises expected margin under the public demand model.
int bestPrice(const Config& c, const State& s, int loc, bool finale, bool service) {
    std::array<int, 3> r{3, 2, idealIce(c, s)};
    int unit = unitIngredientCents(c, r), best = c.minPriceCents, bestV = -1;
    for (int pr = 50; pr <= 220; pr += c.priceStepCents) {
        int v = expectedCups(c, s, loc, pr, finale, service) * (pr - unit);
        if (v > bestV) { bestV = v; best = pr; }
    }
    return best;
}

int expectedProfit(const Config& c, const State& s, int loc, bool finale, bool service) {
    int pr = bestPrice(c, s, loc, finale, service);
    std::array<int, 3> r{3, 2, idealIce(c, s)};
    return expectedCups(c, s, loc, pr, finale, service) * (pr - unitIngredientCents(c, r)) - (finale ? c.festivalFeeCents : c.loc[loc].rentCents);
}

Plan stocked(const Config& c, const State& s, Plan p, int reserve, bool finale, bool service) {
    int want = expectedCups(c, s, p.location, p.priceCents, finale, service);
    stockFor(c, s, p, std::min(want * 12 / 10 + 3, c.stockCap[3]), s.cash - reserve);
    return p;
}

}  // namespace

Plan decide(const Config& c, const State& s, Policy policy) {
    const bool finaleDay = s.day == c.festivalDay && s.festival == FestivalStatus::Booked;
    const bool offered = festivalStatusNow(c, s) == FestivalStatus::Available;
    if (policy == Policy::Idle) {
        Plan p = base(c, s, Suburbs, 90);
        if (finaleDay) p.declineFestival = true;
        return p;
    }
    if (policy == Policy::SuburbMargin || policy == Policy::StationThroughput) {
        const int loc = policy == Policy::SuburbMargin ? Suburbs : Station;
        Plan p = base(c, s, loc, 0);
        if (finaleDay || offered) p.declineFestival = true;
        int reserve = c.loc[loc].rentCents;
        if (loc == Station && !s.service && s.cash >= c.serviceCents + reserve + 600) { p.buyService = true; reserve += c.serviceCents; }
        bool svc = s.service || p.buyService;
        p.priceCents = bestPrice(c, s, loc, false, svc);
        return stocked(c, s, p, reserve, false, svc);
    }
    if (finaleDay) {
        bool svc = s.service;
        int reserve = c.festivalFeeCents;
        Plan p = base(c, s, Park, 0);
        if (!svc && s.cash >= c.serviceCents + reserve + 1200) { p.buyService = true; reserve += c.serviceCents; svc = true; }
        p.priceCents = bestPrice(c, s, Park, true, svc);
        return stocked(c, s, p, reserve, true, svc);
    }
    if (policy == Policy::FestivalBet) {
        // Build trust in the suburbs, book the festival the moment it is offered, then spend on the finale.
        Plan p = base(c, s, Suburbs, 0);
        int reserve = 0;
        if (offered) { p.bookFestival = true; reserve += c.festivalPermitCents + c.festivalFeeCents + 1000; }
        p.priceCents = std::max(c.minPriceCents, bestPrice(c, s, Suburbs, false, s.service) - 5);   // lean toward volume and trust
        return stocked(c, s, p, reserve, false, s.service);
    }
    // Adaptive: greedy expected profit over the three places, buys service when it pays back, books when offered.
    int bestLoc = Suburbs, bestV = INT32_MIN;
    for (int l = 0; l < nLocs; ++l) {
        bool svc = s.service || (!s.service && s.cash >= c.serviceCents + c.loc[l].rentCents + 600);
        int v = expectedProfit(c, s, l, false, svc);
        if (v > bestV) { bestV = v; bestLoc = l; }
    }
    Plan p = base(c, s, bestLoc, 0);
    int reserve = c.loc[bestLoc].rentCents;
    if (!s.service && s.cash >= c.serviceCents + reserve + 600 && bestLoc == Station) { p.buyService = true; reserve += c.serviceCents; }
    if (offered) {
        // Book when the finale is projected to beat a normal day by more than permit + fee.
        int gain = expectedProfit(c, s, Park, true, true) - expectedProfit(c, s, bestLoc, false, s.service);
        if (gain > c.festivalPermitCents) { p.bookFestival = true; reserve += c.festivalPermitCents + c.festivalFeeCents + 800; }
        else p.declineFestival = true;
    }
    bool svc = s.service || p.buyService;
    p.priceCents = bestPrice(c, s, bestLoc, false, svc);
    return stocked(c, s, p, reserve, false, svc);
}

State playWeek(const Config& c, uint64_t seed, Policy policy) {
    State s = newGame(c, seed);
    while (s.phase != Phase::Finished) {
        if (s.phase == Phase::Planning) {
            Plan p = decide(c, s, policy);
            bool ok = commit(c, s, p).has_value();
            for (int guard = 0; !ok && guard < 4; ++guard) {          // unaffordable: shrink, then drop extras
                if (guard == 0) p.buy = {};
                if (guard == 1) { p.bookFestival = false; p.buyCooler = false; p.buyService = false; }
                if (guard == 2) p.declineFestival = true;
                if (guard == 3) { p.location = Suburbs; p.declineFestival = true; }
                ok = commit(c, s, p).has_value();
            }
            if (!ok) { (void)retire(c, s); break; }
        }
        if (s.phase == Phase::Ready) (void)open(c, s);
        if (s.phase == Phase::Open) (void)skip(c, s);
        if (s.phase == Phase::Report) (void)next(c, s);
    }
    return s;
}

}  // namespace lt::fest
