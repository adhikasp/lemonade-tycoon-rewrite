// Headless Festival Week balance runner. Plays whole weeks against the real engine
// (src/festival.cpp) with scripted public-information policies and prints a report.
//   festival_sim [--split tuning|holdout|storm] [--seeds N] [--set key=value]...
//                [--policies a,b,c] [--print-config] [--csv file]
#include "festival_policy.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <string>
#include <vector>

using namespace lt::fest;

namespace {

std::string money(int c) { char b[32]; std::snprintf(b, sizeof b, "%s$%d.%02d", c < 0 ? "-" : "", std::abs(c) / 100, std::abs(c) % 100); return b; }

uint64_t seedFor(int index) { return static_cast<uint32_t>(static_cast<uint32_t>(index + 1) * 2654435761u); }

struct Run { int cash = 0, served = 0, lp = 0, lc = 0, ls = 0, rent = 0, spent = 0; bool cleared = false, bankrupt = false, booked = false, played = false, cooler = false, service = false; int station = 0, park = 0, suburbs = 0, trust = 0; };

Run summarize(const State& s) {
    Run r;
    r.cash = s.cash; r.cleared = s.outcome == Outcome::Cleared; r.bankrupt = s.outcome == Outcome::Bankrupt;
    r.booked = s.festival == FestivalStatus::Booked || s.festival == FestivalStatus::Used;
    r.played = s.festival == FestivalStatus::Used;
    r.cooler = s.cooler; r.service = s.service; r.trust = s.trust;
    for (const DayLedger& d : s.history) {
        r.served += d.served; r.lp += d.lostPrice; r.lc += d.lostCapacity; r.ls += d.lostStock; r.rent += d.rent;
        r.spent += d.purchases;
        (d.location == Station ? r.station : d.location == Park ? r.park : r.suburbs)++;
    }
    return r;
}

double pct(double a, double b) { return b ? 100.0 * a / b : 0.0; }
int quantile(std::vector<int> v, double q) { std::sort(v.begin(), v.end()); return v.empty() ? 0 : v[static_cast<std::size_t>(q * (v.size() - 1))]; }

void wilson(int k, int n, double& lo, double& hi) {
    if (!n) { lo = hi = 0; return; }
    double z = 1.96, p = double(k) / n, d = 1 + z * z / n, c = p + z * z / (2 * n), m = z * std::sqrt(p * (1 - p) / n + z * z / (4.0 * n * n));
    lo = 100 * (c - m) / d; hi = 100 * (c + m) / d;
}

}  // namespace

int main(int argc, char** argv) {
    Config cfg = defaultConfig();
    std::string split = "tuning", csv;
    int nSeeds = 200;
    std::vector<Policy> pols{Policy::SuburbMargin, Policy::StationThroughput, Policy::FestivalBet, Policy::Adaptive, Policy::Idle};
    std::vector<std::string> applied;
    bool printConfig = false;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto val = [&]() -> std::string { if (i + 1 >= argc) { std::fprintf(stderr, "missing value for %s\n", a.c_str()); std::exit(2); } return argv[++i]; };
        if (a == "--split") split = val();
        else if (a == "--seeds") nSeeds = std::atoi(val().c_str());
        else if (a == "--csv") csv = val();
        else if (a == "--print-config") printConfig = true;
        else if (a == "--set") {
            std::string kv = val();
            auto eq = kv.find('=');
            if (eq == std::string::npos) { std::fprintf(stderr, "--set key=value\n"); return 2; }
            auto r = applyOverride(cfg, kv.substr(0, eq), std::atoi(kv.c_str() + eq + 1));
            if (!r) { std::fprintf(stderr, "bad override %s: %s\n", kv.c_str(), r.error().message.c_str()); return 2; }
            applied.push_back(kv);
        } else if (a == "--policies") {
            pols.clear();
            std::string list = val();
            for (size_t p = 0; p < list.size();) {
                size_t e = list.find(',', p); if (e == std::string::npos) e = list.size();
                std::string name = list.substr(p, e - p);
                bool found = false;
                for (int k = 0; k < nPolicies; ++k) if (policyName(static_cast<Policy>(k)) == name) { pols.push_back(static_cast<Policy>(k)); found = true; }
                if (!found) { std::fprintf(stderr, "unknown policy %s\n", name.c_str()); return 2; }
                p = e + 1;
            }
        } else { std::fprintf(stderr, "unknown argument %s\n", a.c_str()); return 2; }
    }
    int base = split == "holdout" ? 15000 : split == "storm" ? 20000 : 0;
    if (split == "storm") (void)applyOverride(cfg, "rain_chance", 55);
    if (split != "tuning" && split != "holdout" && split != "storm") { std::fprintf(stderr, "split must be tuning|holdout|storm\n"); return 2; }
    if (auto v = validate(cfg); !v) { std::fprintf(stderr, "invalid config: %s\n", v.error().message.c_str()); return 2; }
    if (nSeeds < 1 || nSeeds > 5000) { std::fprintf(stderr, "--seeds 1..5000\n"); return 2; }

    std::printf("# Festival Week headless report\n\nsplit %s (seed indices %d..%d, seed = uint32((i+1)*2654435761)), %d weeks per policy\n", split.c_str(), base, base + nSeeds - 1, nSeeds);
    std::printf("overrides: %s\n\n", applied.empty() ? "none" : [&] { static std::string j; j.clear(); for (auto& s : applied) j += s + " "; return j.c_str(); }());
    if (printConfig) std::printf("```\n%s```\n\n", describe(cfg).c_str());

    std::vector<std::vector<Run>> runs(pols.size());
    std::ofstream csvOut;
    if (!csv.empty()) { csvOut.open(csv); csvOut << "policy,seed_index,seed,final_cash_cents,outcome,served,lost_price,lost_capacity,lost_stock,festival_played\n"; }
    for (size_t p = 0; p < pols.size(); ++p)
        for (int i = 0; i < nSeeds; ++i) {
            State s = playWeek(cfg, seedFor(base + i), pols[p]);
            runs[p].push_back(summarize(s));
            if (csvOut) csvOut << policyName(pols[p]) << ',' << base + i << ',' << seedFor(base + i) << ',' << s.cash << ',' << outcomeName(s.outcome) << ',' << runs[p].back().served << ',' << runs[p].back().lp << ',' << runs[p].back().lc << ',' << runs[p].back().ls << ',' << runs[p].back().played << '\n';
        }

    std::printf("## Outcomes by policy\n\n| policy | clear %% (95%% CI) | median | p10 | p90 | bankrupt %% | served/wk | lost price | lost capacity | lost stock | festival played %% |\n|---|---|---|---|---|---|---|---|---|---|---|\n");
    for (size_t p = 0; p < pols.size(); ++p) {
        std::vector<int> cash; int clr = 0, bk = 0, pl = 0; double sv = 0, lp = 0, lc = 0, ls = 0;
        for (const Run& r : runs[p]) { cash.push_back(r.cash); clr += r.cleared; bk += r.bankrupt; pl += r.played; sv += r.served; lp += r.lp; lc += r.lc; ls += r.ls; }
        double lo, hi; wilson(clr, nSeeds, lo, hi);
        std::printf("| %s | %.1f (%.1f-%.1f) | %s | %s | %s | %.1f | %.1f | %.1f | %.1f | %.1f | %.1f |\n", std::string(policyName(pols[p])).c_str(), pct(clr, nSeeds), lo, hi,
                    money(quantile(cash, .5)).c_str(), money(quantile(cash, .1)).c_str(), money(quantile(cash, .9)).c_str(), pct(bk, nSeeds), sv / nSeeds, lp / nSeeds, lc / nSeeds, ls / nSeeds, pct(pl, nSeeds));
    }

    std::printf("\n## Paired comparison (same seeds): row beats column on final cash, %%\n\n| |");
    for (Policy p : pols) std::printf(" %s |", std::string(policyName(p)).c_str());
    std::printf("\n|---|");
    for (size_t k = 0; k < pols.size(); ++k) std::printf("---|");
    std::printf("\n");
    for (size_t a = 0; a < pols.size(); ++a) {
        std::printf("| %s |", std::string(policyName(pols[a])).c_str());
        for (size_t b = 0; b < pols.size(); ++b) {
            if (a == b) { std::printf(" - |"); continue; }
            int win = 0, tie = 0;
            for (int i = 0; i < nSeeds; ++i) { int x = runs[a][i].cash, y = runs[b][i].cash; win += x > y; tie += x == y; }
            std::printf(" %.1f%s |", pct(win, nSeeds), tie ? "*" : "");
        }
        std::printf("\n");
    }
    std::printf("\n(* some ties; ties count for neither side)\n\n## Best policy per seed (strict winner, ties split)\n\n");
    std::vector<double> best(pols.size(), 0.0);
    for (int i = 0; i < nSeeds; ++i) {
        int top = INT32_MIN; for (size_t p = 0; p < pols.size(); ++p) top = std::max(top, runs[p][i].cash);
        int nTop = 0; for (size_t p = 0; p < pols.size(); ++p) nTop += runs[p][i].cash == top;
        for (size_t p = 0; p < pols.size(); ++p) if (runs[p][i].cash == top) best[p] += 1.0 / nTop;
    }
    for (size_t p = 0; p < pols.size(); ++p) std::printf("- %s: %.1f%%\n", std::string(policyName(pols[p])).c_str(), pct(best[p], nSeeds));

    std::printf("\n## Behaviour counts per week (mean)\n\n| policy | days suburbs | days station | days park | service owned %% | cooler owned %% | end trust |\n|---|---|---|---|---|---|---|\n");
    for (size_t p = 0; p < pols.size(); ++p) {
        double sub = 0, sta = 0, par = 0, sv = 0, co = 0, tr = 0;
        for (const Run& r : runs[p]) { sub += r.suburbs; sta += r.station; par += r.park; sv += r.service; co += r.cooler; tr += r.trust; }
        std::printf("| %s | %.2f | %.2f | %.2f | %.1f | %.1f | %.1f |\n", std::string(policyName(pols[p])).c_str(), sub / nSeeds, sta / nSeeds, par / nSeeds, pct(sv, nSeeds), pct(co, nSeeds), tr / nSeeds);
    }
    return 0;
}
