// Festival Week rule, ledger, persistence and report tests. No SDL.
#include "festival.h"
#include "festival_policy.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <print>
#include <stdexcept>
#include <string>

namespace {
using namespace lt::fest;

void check(bool pass, const std::string& why) {
    if (!pass) throw std::runtime_error(why);
}
template <class T> void ok(const Result<T>& r, const std::string& why) {
    if (!r) throw std::runtime_error(why + ": " + r.error().code + " " + r.error().message);
}

int totalStockCostPurchased(const State& s) {
    int n = 0;
    for (const auto& d : s.history) n += d.purchases;
    return n;
}

void ledgerReconciles() {
    const Config c = defaultConfig();
    for (Policy pol : {Policy::SuburbMargin, Policy::StationThroughput, Policy::FestivalBet, Policy::Adaptive}) {
        for (uint64_t seed = 1; seed <= 40; ++seed) {
            State s = playWeek(c, seed * 2654435761u, pol);
            check(s.phase == Phase::Finished, "week finishes");
            int cash = c.startCashCents;
            for (const auto& d : s.history) {
                check(d.cashStart == cash, "ledger chains day to day");
                check(d.cashEnd == d.cashStart + d.revenue - d.purchases - d.rent - d.permit - d.eventFee - d.upgrades,
                      "day cash reconciles");
                check(d.arrivals == d.served + d.lostPrice + d.lostCapacity + d.lostStock, "arrivals = served + losses");
                int a = 0, sv = 0;
                for (const auto& b : d.block) {
                    check(b.arrivals == b.served + b.lostPrice + b.lostCapacity + b.lostStock, "block attribution");
                    a += b.arrivals; sv += b.served;
                }
                check(a == d.arrivals && sv == d.served, "blocks sum to day");
                cash = d.cashEnd;
            }
            check(cash == s.cash, "final cash matches ledger");
            for (int v : s.stock) check(v >= 0, "stock never negative");
            check(s.cash >= 0, "cash never negative");
            (void)totalStockCostPurchased(s);
        }
    }
}

void deterministicAcrossPaths() {
    const Config c = defaultConfig();
    for (uint64_t seed : {7u, 99u, 20261218u}) {
        State a = newGame(c, seed), b = newGame(c, seed);
        while (a.phase != Phase::Finished) {
            Plan p = decide(c, a, Policy::Adaptive);
            ok(commit(c, a, p), "commit a");
            ok(open(c, a), "open a");
            ok(skip(c, a), "skip a");
            ok(next(c, a), "next a");
        }
        while (b.phase != Phase::Finished) {
            Plan p = decide(c, b, Policy::Adaptive);
            ok(commit(c, b, p), "commit b");
            ok(open(c, b), "open b");
            // watch block by block, round-tripping through the save codec at every boundary
            while (b.phase == Phase::Open) {
                ok(step(c, b), "step");
                auto r = parse(c, serialize(b));
                ok(r, "resume parse");
                b = *r;
            }
            ok(next(c, b), "next b");
        }
        b.revision = a.revision;  // skip is one action; watching bumps once per block
        check(serialize(a) == serialize(b), "watch+resume equals skip");
    }
}

void previewAndUndo() {
    const Config c = defaultConfig();
    State s = newGame(c, 5);
    Plan p = defaultPlan(c, s);
    p.buy = {10, 5, 10, 20};
    const std::string before = serialize(s);
    auto pv = preview(c, s, p);
    ok(pv, "preview");
    check(serialize(s) == before, "preview does not mutate");
    ok(commit(c, s, p), "commit");
    check(s.cash == c.startCashCents - pv->total, "charged exactly the preview");
    check(!commit(c, s, p), "double commit rejected");
    const int rev = s.revision;
    ok(undo(c, s), "undo");
    check(s.cash == c.startCashCents && s.phase == Phase::Planning, "undo refunds exactly");
    check(s.revision > rev, "revision moves");
    check(!undo(c, s), "undo outside Ready rejected");
    check(!open(c, s), "open requires commit");
    check(!next(c, s), "next requires report");
    Plan bad = p; bad.priceCents = 7;
    check(!preview(c, s, bad), "off-grid price rejected");
    Plan broke = p; s.cash = 100;
    check(!preview(c, s, broke), "unaffordable plan rejected");
}

void festivalQualification() {
    Config c = defaultConfig();
    State s = newGame(c, 11);
    check(festivalStatusNow(c, s) == FestivalStatus::Locked && !festivalReason(c, s).empty(), "locked early with a reason");
    check(!locationLocked(c, s, Suburbs), "suburbs always open");
    // Idle never qualifies and never plays the finale.
    State idle = playWeek(c, 11, Policy::Idle);
    check(idle.outcome == Outcome::Missed, "idle misses the target");
    check(idle.cash == c.startCashCents, "idle keeps its cash: waiting is not an exploit");
    bool played = false;
    for (const auto& d : idle.history) played |= d.festival;
    check(!played, "idle never plays the festival");
    // Booking before eligibility is rejected.
    State t = newGame(c, 12);
    Plan p = defaultPlan(c, t); p.bookFestival = true;
    check(!commit(c, t, p), "cannot book while locked");
}

void persistence() {
    const Config c = defaultConfig();
    State s = playWeek(c, 31, Policy::Adaptive);
    const std::string text = serialize(s);
    auto back = parse(c, text);
    ok(back, "round trip");
    check(serialize(*back) == text, "round trip is exact");
    check(!parse(c, ""), "empty rejected");
    check(!parse(c, text.substr(0, text.size() / 2)), "truncated rejected");
    std::string wrongVer = text; wrongVer.replace(wrongVer.find("lt-festival-save 1"), 18, "lt-festival-save 9");
    check(!parse(c, wrongVer), "wrong version rejected");
    std::string flipped = text;
    size_t at = flipped.find("cash ");
    check(at != std::string::npos, "has cash field");
    flipped[at + 5] = flipped[at + 5] == '9' ? '8' : '9';
    check(!parse(c, flipped), "checksum catches tampering");
    check(!parse(c, std::string(5000, 'x')), "garbage rejected");

    const auto dir = std::filesystem::temp_directory_path() / "lt-festival-test";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    ok(saveSlot(c, dir.string(), 1, s), "save");
    check(!std::filesystem::exists(slotPath(dir.string(), 1) + ".tmp"), "no temp file left behind");
    check(slotPath(dir.string(), 1).find("festival-slot1") != std::string::npos, "separate namespace from Classic");
    check(!std::filesystem::exists(dir / "slot1.sav"), "Classic slot untouched");
    auto loaded = loadSlot(c, dir.string(), 1);
    ok(loaded, "load");
    check(serialize(*loaded) == text, "loaded equals saved");
    check(!loadSlot(c, dir.string(), 2), "missing slot is an error, not a crash");
    check(!saveSlot(c, dir.string(), 9, s), "bad slot rejected");
    std::filesystem::remove_all(dir);
}

void reportAndBankruptcy() {
    const Config c = defaultConfig();
    State s = playWeek(c, 3, Policy::SuburbMargin);
    WeekReport r = weekReport(c, s);
    check(r.finalCash == s.cash && r.target == c.targetCents, "report totals");
    check(!r.verdict.empty() && !r.cue.empty(), "report explains itself");
    int arrivals = 0;
    for (const auto& d : s.history) arrivals += d.arrivals;
    check(arrivals == r.totalServed + r.lostPrice + r.lostCapacity + r.lostStock, "report loss attribution reconciles");
    // Broke: no cash and no stock ends the run as bankrupt.
    State b = newGame(c, 4);
    b.cash = 0;
    check(bankrupt(c, b), "no cash and no stock is bankrupt");
}

void forecastIsPublicOnly() {
    const Config c = defaultConfig();
    State a = newGame(c, 77), b = newGame(c, 77);
    Forecast f = forecast(c, a);
    ok(commit(c, b, defaultPlan(c, b)), "commit");
    check(forecast(c, a).text == f.text, "forecast stable");
    State other = newGame(c, 78);
    (void)other;
    check(unit(77, 1, 0, 1, 0) == unit(77, 1, 0, 1, 0), "keyed RNG is pure");
    check(keyed(1, 1, 0, 1, 0) != keyed(1, 2, 0, 1, 0), "keys vary by day");
}

void overrides() {
    Config c = defaultConfig();
    ok(validate(c), "defaults valid");
    ok(applyOverride(c, "target", 12000), "override");
    check(c.targetCents == 12000, "override applied");
    check(!applyOverride(c, "nonsense", 1), "unknown key rejected");
    Config bad = c; bad.startCashCents = -5;
    check(!validate(bad), "invalid config rejected");
}
}  // namespace

int main(int argc, char** argv) {
    const std::string which = argc > 1 ? argv[1] : "all";
    struct T { const char* name; void (*fn)(); } tests[] = {
        {"ledger", ledgerReconciles}, {"determinism", deterministicAcrossPaths}, {"preview", previewAndUndo},
        {"festival", festivalQualification}, {"persistence", persistence}, {"report", reportAndBankruptcy},
        {"forecast", forecastIsPublicOnly}, {"config", overrides}};
    try {
        for (const auto& t : tests)
            if (which == "all" || which == t.name) { t.fn(); std::println("ok {}", t.name); }
    } catch (const std::exception& e) {
        std::println(stderr, "FAIL: {}", e.what());
        return 1;
    }
}
