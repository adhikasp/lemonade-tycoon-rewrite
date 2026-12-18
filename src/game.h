// game.h — state and day simulation for Lemonade Tycoon (native rewrite).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include "data.h"

namespace lt {

struct DayResult {
    int day = 0, weather = 0, temp = 25;
    int customers = 0, missed = 0, sold = 0;
    double price = 1.0;
    double revenue = 0, stockUsed = 0, stockLost = 0, rent = 0, wages = 0, marketing = 0, earnings = 0;
    int meltedIce = 0;
    double satisfaction = 0;
    double cashAfter = 0;
    bool record = false;
};

struct GameState {
    bool valid = false;
    std::string company;
    int day = 1;
    double cash = 50.0;
    int location = 0;
    int recipe[3] = {4, 2, 2};   // lemons, sugar, ice per pitcher
    double price = 1.00;
    int inv[4] = {24, 24, 50, 75};  // lemons, sugar, ice, cups
    bool owned[16] = {};
    bool staff[4] = {};
    int marketing = 0;
    double satisfaction = 70.0;
    double popularity = 60.0;
    double bestProfit = 0.0;
    int temp = 25;
    int weather = 0;
    int nextTemp = 25;
    int nextWeather = 0;
    int daysInBusiness = 0;
    double totalRevenue = 0.0;
    double totalSpend = 0.0;
    std::vector<DayResult> history;
    uint64_t rngState = 0x9E3779B97F4A7C15ULL;

    // ---------------------------------------------------------------- RNG
    uint32_t rnd() {
        uint64_t x = rngState;
        x ^= x >> 12; x ^= x << 25; x ^= x >> 27;
        rngState = x;
        return (uint32_t)((x * 0x2545F4914F6CDD1DULL) >> 32);
    }
    double rnd01() { return rnd() / 4294967296.0; }
    double rndRange(double a, double b) { return a + (b - a) * rnd01(); }
    void seed(uint64_t s) { rngState = s ? s : 0x9E3779B97F4A7C15ULL; for (int i = 0; i < 4; i++) rnd(); }

    // ---------------------------------------------------------------- setup
    void reset(const std::string& name, uint64_t seedVal = 0) {
        valid = true;
        company = name;
        day = 1; cash = 50.0; location = 0;
        recipe[0] = 4; recipe[1] = 2; recipe[2] = 2;
        price = 1.00;
        inv[LEMONS] = 24; inv[SUGAR] = 24; inv[ICE] = 50; inv[CUPS] = 75;
        for (auto& b : owned) b = false;
        for (auto& b : staff) b = false;
        marketing = 0;
        satisfaction = 70.0; popularity = 60.0; bestProfit = 0.0;
        temp = 25; weather = 0;
        daysInBusiness = 0; totalRevenue = 0; totalSpend = 0;
        history.clear();
        if (seedVal) seed(seedVal); else seed(0x1234ABCDULL + (uint64_t)rnd());
        rollTomorrow();
    }

    // ---------------------------------------------------------------- modifiers
    double sumDemandMul() const {
        double m = 1.0;
        for (size_t i = 0; i < upgrades().size(); i++) if (owned[i]) m += upgrades()[i].demandMul;
        for (size_t i = 0; i < staffDefs().size(); i++) if (staff[i]) m += staffDefs()[i].demandMul;
        m += marketingTiers()[marketing].boost;
        return m;
    }
    double sumMissReduce() const {
        double r = 0.0;
        for (size_t i = 0; i < upgrades().size(); i++) if (owned[i]) r += upgrades()[i].missReduce;
        for (size_t i = 0; i < staffDefs().size(); i++) if (staff[i]) r += staffDefs()[i].missReduce;
        return r;
    }
    double lemonYieldBonus() const {
        double r = 0.0;
        for (size_t i = 0; i < upgrades().size(); i++) if (owned[i]) r += upgrades()[i].lemonYield;
        return r;
    }
    double iceSaveFrac() const {
        double r = 0.0;
        for (size_t i = 0; i < upgrades().size(); i++) if (owned[i]) r += upgrades()[i].iceSave;
        return std::min(r, 0.75);
    }
    double meltFrac() const {
        double keep = 0.0;
        for (size_t i = 0; i < upgrades().size(); i++) if (owned[i]) keep += upgrades()[i].meltFrac;
        return std::clamp(1.0 - keep, 0.0, 1.0);
    }
    bool hasIceMaker() const {
        for (size_t i = 0; i < upgrades().size(); i++) if (owned[i] && upgrades()[i].freeIce) return true;
        return false;
    }
    double qualityBonus() const {
        double b = 0.0;
        if (owned[2]) b += 0.03;   // Miracle 9000
        if (owned[6]) b += 0.03;   // Classic Stand
        if (owned[12]) b += 0.08;  // Castle Stand
        return b;
    }
    double dailyWages() const {
        double w = 0.0;
        for (size_t i = 0; i < staffDefs().size(); i++) if (staff[i]) w += staffDefs()[i].wage;
        return w;
    }

    // ---------------------------------------------------------------- recipe math
    double cupsPerPitcher() const {
        double L = recipe[0], S = recipe[1], I = recipe[2];
        double c = L * (1.0 + lemonYieldBonus()) + 2.0 * (S + I);
        return std::max(1.0, std::round(c));
    }
    double icePerPitcher() const { return recipe[2] * (1.0 - iceSaveFrac()); }
    double costPerCup() const {
        double cpp = cupsPerPitcher();
        double c = recipe[0] * supplies()[LEMONS].unitCost + recipe[1] * supplies()[SUGAR].unitCost +
                   icePerPitcher() * supplies()[ICE].unitCost + cpp * supplies()[CUPS].unitCost;
        return c / cpp;
    }
    // Taste 0..1 for the current recipe at the given temperature.
    double taste(int atTemp) const {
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
    int tasteStars() const {  // 1..5
        double t = taste(temp);
        return std::clamp(1 + (int)std::floor((t - 0.2) * 5.5), 1, 5);
    }

    // ---------------------------------------------------------------- helpers
    bool canAfford(double priceTag) const { return cash >= priceTag; }

    bool buyPack(int kind, int packIdx) {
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

    bool buyUpgrade(int idx) {
        if (idx < 0 || idx >= (int)upgrades().size() || owned[idx]) return false;
        double p = upgrades()[idx].price;
        if (cash + 1e-9 < p) return false;
        cash -= p;
        totalSpend += p;
        owned[idx] = true;
        return true;
    }

    bool toggleStaff(int idx) {
        if (idx < 0 || idx >= (int)staffDefs().size()) return false;
        staff[idx] = !staff[idx];
        return true;
    }

    bool setLocation(int idx) {
        const auto& locs = locations();
        if (idx < 0 || idx >= (int)locs.size()) return false;
        if (idx == location) return true;
        // Moving in requires enough cash to cover the first day's rent.
        if (cash + 1e-9 < locs[idx].rent) return false;
        location = idx;
        return true;
    }

    // price of cups we could still make from stock, using whole pitchers
    int producibleCups() const {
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
    void rollTomorrow() {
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

    double tempMul(int t) const {
        if (t <= 10) return 0.45;
        if (t <= 20) return 0.45 + (t - 10) * 0.04;       // -> 0.85
        if (t <= 26) return 0.85 + (t - 20) * 0.0333;     // -> 1.05
        if (t <= 32) return 1.05 + (t - 26) * 0.05;       // -> 1.35
        return std::min(1.55, 1.35 + (t - 32) * 0.025);
    }
    double weatherMul(int w) const {
        switch (w & 3) { case 0: return 1.05; case 1: return 1.20; case 2: return 0.85; default: return 0.50; }
    }
    // Expected customers for a given day (no jitter). Used by UI forecast too.
    double expectedCustomers() const {
        const auto& loc = locations()[location];
        double p = 12.0 * loc.traffic;
        p *= weatherMul(weather) * tempMul(temp);
        p *= std::exp(-2.2 * (price - 1.0));
        p *= (0.45 + satisfaction / 127.0);
        p *= (0.65 + 0.5 * taste(temp));
        p *= sumDemandMul();
        return p;
    }
    double missRateBase() const {
        return std::clamp(0.14 - sumMissReduce(), 0.02, 0.5);
    }

    // ---------------------------------------------------------------- the day
    DayResult runDay() {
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
        if (history.size() > 60) history.erase(history.begin());
        return r;
    }

    // Advance to the next morning (call after the results screen).
    void advanceDay() {
        day++;
        temp = nextTemp;
        weather = nextWeather;
        rollTomorrow();
        if (hasIceMaker()) inv[ICE] = std::min(supplies()[ICE].cap, inv[ICE] + 100);
        popularity = 0.8 * popularity + 0.2 * satisfaction;
    }

    bool bankrupt() const { return cash < 0.0; }

    // ---------------------------------------------------------------- save / load
    bool save(const std::string& path) const {
        std::ofstream f(path);
        if (!f) return false;
        f.precision(10);
        f << "lt-native-save 1\n";
        f << "company " << company.size() << "\n" << company << "\n";
        f << "day " << day << " cash " << cash << " location " << location << " price " << price << "\n";
        f << "recipe " << recipe[0] << " " << recipe[1] << " " << recipe[2] << "\n";
        f << "inv " << inv[0] << " " << inv[1] << " " << inv[2] << " " << inv[3] << "\n";
        f << "marketing " << marketing << " satisfaction " << satisfaction << " popularity " << popularity << "\n";
        f << "bestProfit " << bestProfit << " temp " << temp << " weather " << weather << "\n";
        f << "nextTemp " << nextTemp << " nextWeather " << nextWeather << "\n";
        f << "totals " << daysInBusiness << " " << totalRevenue << " " << totalSpend << "\n";
        f << "rng " << rngState << "\n";
        f << "owned";
        for (size_t i = 0; i < upgrades().size(); i++) f << " " << (owned[i] ? 1 : 0);
        f << "\nstaff";
        for (size_t i = 0; i < staffDefs().size(); i++) f << " " << (staff[i] ? 1 : 0);
        f << "\nhistory " << history.size() << "\n";
        for (const auto& r : history) {
            f << r.day << " " << r.weather << " " << r.temp << " " << r.customers << " " << r.missed << " "
              << r.sold << " " << r.price << " " << r.revenue << " " << r.stockUsed << " " << r.stockLost << " "
              << r.rent << " " << r.wages << " " << r.marketing << " " << r.earnings << " " << r.meltedIce << " "
              << r.satisfaction << " " << (r.record ? 1 : 0) << " " << r.cashAfter << "\n";
        }
        return true;
    }

    static bool readMeta(const std::string& path, std::string& name, int& day, double& cash) {
        std::ifstream f(path);
        if (!f) return false;
        std::string tag; int ver;
        if (!(f >> tag >> ver) || tag != "lt-native-save") return false;
        f >> tag;
        if (tag != "company") return false;
        size_t n = 0; f >> n;
        f.get();  // newline
        std::getline(f, name);
        int d = 1; double c = 0; int loc = 0; double p = 1;
        if (!(f >> tag >> d >> tag >> c >> tag >> loc >> tag >> p)) return false;
        day = d; cash = c;
        return true;
    }

    bool load(const std::string& path) {
        std::ifstream f(path);
        if (!f) return false;
        std::string tag; int ver;
        if (!(f >> tag >> ver) || tag != "lt-native-save") return false;
        GameState s;
        f >> tag; if (tag != "company") return false;
        size_t n = 0; f >> n; f.get();
        std::getline(f, s.company);
        if (!(f >> tag >> s.day >> tag >> s.cash >> tag >> s.location >> tag >> s.price)) return false;
        if (!(f >> tag >> s.recipe[0] >> s.recipe[1] >> s.recipe[2])) return false;
        if (!(f >> tag >> s.inv[0] >> s.inv[1] >> s.inv[2] >> s.inv[3])) return false;
        if (!(f >> tag >> s.marketing >> tag >> s.satisfaction >> tag >> s.popularity)) return false;
        if (!(f >> tag >> s.bestProfit >> tag >> s.temp >> tag >> s.weather)) return false;
        if (!(f >> tag >> s.nextTemp >> tag >> s.nextWeather)) return false;
        if (!(f >> tag >> s.daysInBusiness >> s.totalRevenue >> s.totalSpend)) return false;
        if (!(f >> tag >> s.rngState)) return false;
        f >> tag;
        for (size_t i = 0; i < upgrades().size(); i++) { int v = 0; f >> v; s.owned[i] = v != 0; }
        f >> tag;
        for (size_t i = 0; i < staffDefs().size(); i++) { int v = 0; f >> v; s.staff[i] = v != 0; }
        f >> tag;
        size_t hn = 0; f >> hn;
        s.history.resize(hn);
        for (size_t i = 0; i < hn; i++) {
            auto& r = s.history[i]; int rec = 0; double ca = 0;
            f >> r.day >> r.weather >> r.temp >> r.customers >> r.missed >> r.sold >> r.price >> r.revenue >>
                r.stockUsed >> r.stockLost >> r.rent >> r.wages >> r.marketing >> r.earnings >> r.meltedIce >>
                r.satisfaction >> rec >> ca;
            r.record = rec != 0; r.cashAfter = ca;
        }
        if (!f) return false;
        s.valid = true;
        *this = s;
        return true;
    }
};

}  // namespace lt
