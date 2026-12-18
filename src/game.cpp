#include "game.h"

#include <algorithm>
#include <cmath>

namespace lt {

// ---------------------------------------------------------------- RNG
uint32_t GameState::rnd() {
    uint64_t x = rngState;
    x ^= x >> 12; x ^= x << 25; x ^= x >> 27;
    rngState = x;
    return (uint32_t)((x * 0x2545F4914F6CDD1DULL) >> 32);
}
double GameState::rnd01() { return rnd() / 4294967296.0; }
double GameState::rndRange(double a, double b) { return a + (b - a) * rnd01(); }
void GameState::seed(uint64_t s) { rngState = s ? s : 0x9E3779B97F4A7C15ULL; for (int i = 0; i < 4; i++) rnd(); }

// ---------------------------------------------------------------- setup
void GameState::reset(const std::string& name, uint64_t seedVal) {
    valid = true;
    company = name;
    day = 1; cash = 50.0; location = 0;
    recipe = {4, 2, 2};
    price = 1.00;
    inv = {24, 24, 50, 75};
    owned.fill(false);
    staff.fill(false);
    marketing = 0;
    satisfaction = 70.0; popularity = 60.0; bestProfit = 0.0;
    temp = 25; weather = 0;
    daysInBusiness = 0; totalRevenue = 0; totalSpend = 0;
    history.clear();
    if (seedVal) seed(seedVal); else seed(0x1234ABCDULL + (uint64_t)rnd());
    rollTomorrow();
}

// ---------------------------------------------------------------- modifiers
double GameState::sumDemandMul() const {
    double m = 1.0;
    for (size_t i = 0; i < upgrades().size(); i++) if (owned[i]) m += upgrades()[i].demandMul;
    for (size_t i = 0; i < staffDefs().size(); i++) if (staff[i]) m += staffDefs()[i].demandMul;
    m += marketingTiers()[marketing].boost;
    return m;
}
double GameState::sumMissReduce() const {
    double r = 0.0;
    for (size_t i = 0; i < upgrades().size(); i++) if (owned[i]) r += upgrades()[i].missReduce;
    for (size_t i = 0; i < staffDefs().size(); i++) if (staff[i]) r += staffDefs()[i].missReduce;
    return r;
}
double GameState::lemonYieldBonus() const {
    double r = 0.0;
    for (size_t i = 0; i < upgrades().size(); i++) if (owned[i]) r += upgrades()[i].lemonYield;
    return r;
}
double GameState::iceSaveFrac() const {
    double r = 0.0;
    for (size_t i = 0; i < upgrades().size(); i++) if (owned[i]) r += upgrades()[i].iceSave;
    return std::min(r, 0.75);
}
double GameState::meltFrac() const {
    double keep = 0.0;
    for (size_t i = 0; i < upgrades().size(); i++) if (owned[i]) keep += upgrades()[i].meltFrac;
    return std::clamp(1.0 - keep, 0.0, 1.0);
}
bool GameState::hasIceMaker() const {
    for (size_t i = 0; i < upgrades().size(); i++) if (owned[i] && upgrades()[i].freeIce) return true;
    return false;
}
double GameState::qualityBonus() const {
    double b = 0.0;
    if (owned[2]) b += 0.03;   // Miracle 9000
    if (owned[6]) b += 0.03;   // Classic Stand
    if (owned[12]) b += 0.08;  // Castle Stand
    return b;
}
double GameState::dailyWages() const {
    double w = 0.0;
    for (size_t i = 0; i < staffDefs().size(); i++) if (staff[i]) w += staffDefs()[i].wage;
    return w;
}

// ---------------------------------------------------------------- recipe math
double GameState::cupsPerPitcher() const {
    double L = recipe[0], S = recipe[1], I = recipe[2];
    double c = L * (1.0 + lemonYieldBonus()) + 2.0 * (S + I);
    return std::max(1.0, std::round(c));
}
double GameState::icePerPitcher() const { return recipe[2] * (1.0 - iceSaveFrac()); }
double GameState::costPerCup() const {
    double cpp = cupsPerPitcher();
    double c = recipe[0] * supplies()[LEMONS].unitCost + recipe[1] * supplies()[SUGAR].unitCost +
               icePerPitcher() * supplies()[ICE].unitCost + cpp * supplies()[CUPS].unitCost;
    return c / cpp;
}
// Taste 0..1 for the current recipe at the given temperature.
double GameState::taste(int atTemp) const {
    double L = recipe[0], S = recipe[1], I = recipe[2];
    if (L <= 0) return 0.2;
    double idealS = 0.5 * L;
    double sugarBal = std::exp(-0.35 * std::fabs(S - idealS));
    double heat = std::clamp((atTemp - 18.0) / 14.0, 0.0, 1.0);
    double idealI = 0.5 * L * heat;
    double iceBal = std::exp(-0.4 * std::fabs(I - idealI));
    double t = 0.45 + 0.30 * sugarBal + 0.25 * iceBal + qualityBonus();
    return std::clamp(t, 0.0, 1.0);
}
int GameState::tasteStars() const {  // 1..5
    double t = taste(temp);
    return std::clamp(1 + (int)std::floor((t - 0.2) * 5.5), 1, 5);
}

// ---------------------------------------------------------------- helpers
bool GameState::canAfford(double priceTag) const { return cash >= priceTag; }

bool GameState::buyPack(int kind, int packIdx) {
    if (kind < 0 || kind >= NKINDS) return false;
    const auto& sd = supplies()[kind];
    if (packIdx < 0 || packIdx >= (int)sd.packs.size()) return false;
    const Pack& p = sd.packs[packIdx];
    if (inv[kind] + p.qty > sd.cap) return false;
    if (cash + 1e-9 < p.price) return false;
    cash -= p.price;
    totalSpend += p.price;
    inv[kind] += p.qty;
    return true;
}

bool GameState::buyUpgrade(int idx) {
    if (idx < 0 || idx >= (int)upgrades().size() || owned[idx]) return false;
    double p = upgrades()[idx].price;
    if (cash + 1e-9 < p) return false;
    cash -= p;
    totalSpend += p;
    owned[idx] = true;
    return true;
}

bool GameState::toggleStaff(int idx) {
    if (idx < 0 || idx >= (int)staffDefs().size()) return false;
    staff[idx] = !staff[idx];
    return true;
}

bool GameState::setLocation(int idx) {
    const auto& locs = locations();
    if (idx < 0 || idx >= (int)locs.size()) return false;
    if (idx == location) return true;
    // Moving in requires enough cash to cover the first day's rent.
    if (cash + 1e-9 < locs[idx].rent) return false;
    location = idx;
    return true;
}

// price of cups we could still make from stock, using whole pitchers
int GameState::producibleCups() const {
    double cpp = cupsPerPitcher();
    double L = recipe[0], S = recipe[1], I = icePerPitcher();
    double maxP = 1e9;
    if (L > 0) maxP = std::min(maxP, inv[LEMONS] / L);
    if (S > 0) maxP = std::min(maxP, inv[SUGAR] / S);
    if (I > 0) maxP = std::min(maxP, inv[ICE] / I);
    maxP = std::min(maxP, inv[CUPS] / cpp);
    if (maxP < 0) maxP = 0;
    return (int)std::floor(maxP * cpp);
}

// ---------------------------------------------------------------- weather
void GameState::rollTomorrow() {
    // Temperature random-walk in 10..40 C, weather weighted by temperature.
    double t = temp + rndRange(-4.5, 4.5);
    if (temp >= 32) t -= 2.0;
    nextTemp = (int)std::lround(std::clamp(t, 10.0, 40.0));
    double wSun = 25, wHot = (nextTemp >= 26 ? 20.0 : 4.0), wCloud = 30, wRain = 25;
    double tot = wSun + wHot + wCloud + wRain;
    double r = rnd01() * tot;
    if (r < wSun) nextWeather = 0;
    else if (r < wSun + wHot) nextWeather = 1;
    else if (r < wSun + wHot + wCloud) nextWeather = 2;
    else nextWeather = 3;
}

double GameState::tempMul(int t) const {
    if (t <= 10) return 0.45;
    if (t <= 20) return 0.45 + (t - 10) * 0.04;       // -> 0.85
    if (t <= 26) return 0.85 + (t - 20) * 0.0333;     // -> 1.05
    if (t <= 32) return 1.05 + (t - 26) * 0.05;       // -> 1.35
    return std::min(1.55, 1.35 + (t - 32) * 0.025);
}
double GameState::weatherMul(int w) const {
    switch (w & 3) { case 0: return 1.05; case 1: return 1.20; case 2: return 0.85; default: return 0.50; }
}
// Expected customers for a given day (no jitter). Used by UI forecast too.
double GameState::expectedCustomers() const {
    const auto& loc = locations()[location];
    double p = 12.0 * loc.traffic;
    p *= weatherMul(weather) * tempMul(temp);
    p *= std::exp(-2.2 * (price - 1.0));
    p *= (0.45 + satisfaction / 127.0);
    p *= (0.65 + 0.5 * taste(temp));
    p *= sumDemandMul();
    return p;
}
double GameState::missRateBase() const {
    return std::clamp(0.14 - sumMissReduce(), 0.02, 0.5);
}

// ---------------------------------------------------------------- the day
DayResult GameState::runDay() {
    DayResult r;
    r.day = day; r.weather = weather; r.temp = temp; r.price = price;
    const auto& loc = locations()[location];

    double potential = expectedCustomers() * rndRange(0.92, 1.08);
    int customers = std::max(0, (int)std::llround(potential));

    double mr = missRateBase() + rndRange(-0.02, 0.04);
    int missed = (int)std::llround(customers * std::clamp(mr, 0.02, 0.5));

    int avail = producibleCups();
    int wanted = std::max(0, customers - missed);
    int sold = std::min(wanted, avail);
    missed += (wanted - sold);  // turned away at the stand

    // Consume ingredients proportionally to cups sold.
    double cpp = cupsPerPitcher();
    double batches = sold / cpp;
    int lemUsed = std::min(inv[LEMONS], (int)std::llround(batches * recipe[0]));
    int sugUsed = std::min(inv[SUGAR], (int)std::llround(batches * recipe[1]));
    int iceUsed = std::min(inv[ICE], (int)std::llround(batches * icePerPitcher()));

    inv[LEMONS] -= lemUsed; inv[SUGAR] -= sugUsed; inv[ICE] -= iceUsed; inv[CUPS] -= sold;

    // Leftover ice melts (partly, with upgrades).
    int melted = (int)std::llround(inv[ICE] * meltFrac());
    inv[ICE] -= melted;

    r.customers = customers;
    r.missed = missed;
    r.sold = sold;
    r.revenue = sold * price;
    r.stockUsed = lemUsed * supplies()[LEMONS].unitCost + sugUsed * supplies()[SUGAR].unitCost +
                  iceUsed * supplies()[ICE].unitCost + sold * supplies()[CUPS].unitCost;
    r.stockLost = melted * supplies()[ICE].unitCost;
    r.rent = loc.rent;
    r.wages = dailyWages();
    r.marketing = marketingTiers()[marketing].cost;
    r.earnings = r.revenue - r.stockUsed - r.stockLost - r.rent - r.wages - r.marketing;
    r.meltedIce = melted;

    // Satisfaction target.
    double tst = taste(temp);
    double pricePenalty = std::max(0.0, price - 1.0) * 0.55;
    double priceReward = std::max(0.0, 1.0 - price) * 0.20;
    double serveRatio = customers > 0 ? 1.0 - (double)missed / customers : 1.0;
    double target = 100.0 * (0.50 * tst + 0.30 * std::clamp(serveRatio, 0.0, 1.0) +
                             0.20 * (1.0 - std::clamp(pricePenalty - priceReward, 0.0, 1.0)));
    target = std::clamp(target + rndRange(-3, 3), 5.0, 99.0);
    satisfaction = std::clamp(satisfaction + 0.5 * (target - satisfaction), 5.0, 99.0);
    r.satisfaction = satisfaction;

    cash += r.earnings;
    r.cashAfter = cash;
    totalRevenue += r.revenue;
    if (r.earnings > bestProfit) { bestProfit = r.earnings; r.record = r.earnings > 0; }
    daysInBusiness++;
    history.push_back(r);
    if (history.size() > historyLimit) history.erase(history.begin());
    return r;
}

// Advance to the next morning (call after the results screen).
void GameState::advanceDay() {
    day++;
    temp = nextTemp;
    weather = nextWeather;
    rollTomorrow();
    if (hasIceMaker()) inv[ICE] = std::min(supplies()[ICE].cap, inv[ICE] + 100);
    popularity = 0.8 * popularity + 0.2 * satisfaction;
}

bool GameState::bankrupt() const { return cash < 0.0; }


} // namespace lt
