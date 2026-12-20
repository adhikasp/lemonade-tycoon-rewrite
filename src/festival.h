#pragma once
// Festival Week: a 7-day scenario layered next to Classic. SDL-free, integer cents,
// pure phase transitions, and RNG keyed by (seed, day, location, channel, index) so
// that watching, skipping, resuming or previewing can never change an outcome.

#include <array>
#include <cstdint>
#include <expected>
#include <string>
#include <string_view>
#include <vector>

namespace lt::fest {

inline constexpr int scenarioVersion = 1;
inline constexpr int days = 7;
inline constexpr int nBlocks = 3;       // Morning, Rush, Late
inline constexpr int nLocs = 3;         // Suburbs, Station, Park
inline constexpr int nInputs = 4;       // lemons, sugar, ice, cups
inline constexpr int cupsPerPitcher = 10;

enum Loc { Suburbs = 0, Station = 1, Park = 2 };
enum Block { Morning = 0, Rush = 1, Late = 2 };
enum Weather { Sunny = 0, Cloudy = 1, Rainy = 2 };
enum class Phase { Planning, Ready, Open, Report, Finished };
enum class Outcome { None, Cleared, Missed, Bankrupt };
enum class FestivalStatus { Locked, Available, Booked, Declined, Missed, Used };
enum class Loss { Price, Capacity, Stock };

struct LocationDef {
    std::string_view name, tagline;
    int rentCents;
    int refPriceCents;                          // what a typical customer here expects to pay
    std::array<int, nBlocks> arrivals;          // mean arrivals per block (sunny, trust 50)
    std::array<int, nBlocks> capacity;          // raw cups servable per block
    std::array<int, 3> weatherPct;              // arrival multiplier % for sunny/cloudy/rainy
    int variancePct;                            // +/- spread of arrivals
    int trustWeightPct;                         // % arrival swing for +/-50 trust
};

struct Config {
    int version = scenarioVersion;
    int startCashCents = 5000;
    int targetCents = 9500;
    int startTrust = 40;
    std::array<int, nInputs> unitCents{25, 10, 5, 6};   // lemon, sugar, ice, cup
    std::array<int, nInputs> stockCap{40, 40, 80, 100};
    int minPriceCents = 25, maxPriceCents = 300, priceStepCents = 5;
    int maxLemons = 6, maxSugar = 5, maxIce = 8;
    int coolerCents = 400, serviceCents = 350, serviceRushCapacity = 12;
    int iceLossPct = 60, iceLossCoolerPct = 20, lemonSpoilPct = 15;
    int festivalPermitCents = 800, festivalFeeCents = 900;
    int festivalCutoffDay = 5, festivalOpensDay = 3, festivalDay = 7;
    int festivalTrustNeeded = 50, festivalServedNeeded = 25;
    int festivalArrivalPct = 200, festivalRefPct = 115, festivalRainPct = 40;
    int rainChanceBasePct = 25;
    std::array<LocationDef, nLocs> loc{{
        {"Suburbs", "Steady regulars, no rent", 0, 90, {7, 9, 6}, {10, 14, 10}, {110, 95, 70}, 15, 100},
        {"Station", "Rush crowd, capacity-bound", 900, 95, {8, 28, 5}, {10, 18, 8}, {105, 95, 80}, 25, 40},
        {"Park", "Weather and events", 300, 95, {6, 14, 14}, {10, 14, 14}, {135, 90, 25}, 40, 60}}};
};

struct Plan {
    int location = Suburbs;
    std::array<int, nInputs> buy{};            // units to buy this morning
    std::array<int, 3> recipe{3, 2, 3};        // lemons, sugar, ice per pitcher
    int priceCents = 90;
    bool buyCooler = false, buyService = false;
    bool bookFestival = false, declineFestival = false;
};

struct BlockResult {
    int arrivals = 0, served = 0, lostPrice = 0, lostCapacity = 0, lostStock = 0;
    int revenueCents = 0, capacity = 0;
};

struct DayLedger {
    int day = 0, location = 0, weather = 0, tempC = 0, priceCents = 0;
    bool festival = false;
    std::array<BlockResult, nBlocks> block{};
    int arrivals = 0, served = 0, lostPrice = 0, lostCapacity = 0, lostStock = 0;
    int cashStart = 0, revenue = 0, purchases = 0, rent = 0, permit = 0, eventFee = 0, upgrades = 0, cashEnd = 0;
    int wasteCents = 0, trustStart = 0, trustEnd = 0, qualityPct = 0;
    int stockCostUsed = 0;
    std::string headline;
};

struct Forecast {
    int day = 0, tempLo = 0, tempHi = 0, rainPct = 0;
    std::string text;
};

struct CostBreakdown {
    int purchases = 0, rent = 0, permit = 0, eventFee = 0, upgrades = 0, total = 0;
    int cashAfter = 0;
    int cupsPossible = 0;       // after purchase, for this recipe
    int qualityPct = 0;         // estimate at the forecast midpoint temperature
    const char* limiting = "cups";  // which input caps cups_possible
    int unitMarginCents = 0;    // price minus ingredient cost per cup
};

struct Err { std::string code, message; };
template <class T = void> using Result = std::expected<T, Err>;

struct State {
    int version = scenarioVersion;
    uint64_t seed = 1;
    Phase phase = Phase::Planning;
    Outcome outcome = Outcome::None;
    int day = 1, blocksDone = 0;
    int revision = 0;
    int cash = 0;
    std::array<int, nInputs> stock{};
    bool cooler = false, service = false;
    int trust = 40, totalServed = 0;
    FestivalStatus festival = FestivalStatus::Locked;
    FestivalStatus prevFestival = FestivalStatus::Locked;   // restored by undo
    Plan plan{};
    CostBreakdown paid{};          // what the committed plan charged (for undo)
    int weather = 0, tempC = 0;    // realized only once the day is open
    bool weatherKnown = false;
    DayLedger today{};
    std::vector<DayLedger> history;
};

// ---- configuration -------------------------------------------------------------
Config defaultConfig();
Result<> validate(const Config&);
Result<> applyOverride(Config&, std::string_view key, int value);   // for sensitivity runs
std::string describe(const Config&);                                 // published, human-readable

// ---- RNG: pure, keyed, independent of action order ---------------------------
uint64_t keyed(uint64_t seed, int day, int loc, int channel, uint64_t index);
double unit(uint64_t seed, int day, int loc, int channel, uint64_t index);

// ---- queries ------------------------------------------------------------------
State newGame(const Config&, uint64_t seed);
Forecast forecast(const Config&, const State&);          // public; never reads realized weather
int qualityPct(const Config&, const std::array<int, 3>& recipe, int tempC);
int unitIngredientCents(const Config&, const std::array<int, 3>& recipe);
int cupsPossible(const std::array<int, nInputs>& stock, const std::array<int, 3>& recipe);
int stockValueCents(const Config&, const std::array<int, nInputs>& stock);
FestivalStatus festivalStatusNow(const Config&, const State&);
std::string festivalReason(const Config&, const State&);  // why locked / missed / available
bool locationLocked(const Config&, const State&, int loc, std::string* why = nullptr);
bool bankrupt(const Config&, const State&);
Plan defaultPlan(const Config&, const State&);
Result<CostBreakdown> preview(const Config&, const State&, const Plan&);   // never mutates

// ---- transitions (each bumps state.revision on success) ------------------------
Result<> commit(const Config&, State&, const Plan&);    // Planning -> Ready; charges once
Result<> undo(const Config&, State&);                   // Ready -> Planning; refunds exactly
Result<> open(const Config&, State&);                   // Ready -> Open
Result<BlockResult> step(const Config&, State&);        // Open: resolve one block; last one settles -> Report
Result<> skip(const Config&, State&);                   // Open: resolve remaining blocks
Result<> next(const Config&, State&);                   // Report -> Planning (or Finished)
Result<> retire(const Config&, State&);                 // abandon the week early (counts as a miss)

std::string_view phaseName(Phase);
std::string_view outcomeName(Outcome);
std::string_view festivalName(FestivalStatus);
std::string_view lossName(Loss);
std::string_view weatherName(int);

// Week report: cash path, loss attribution totals and a counterfactual estimate.
struct WeekReport {
    int finalCash = 0, target = 0, gap = 0;
    int totalServed = 0, lostPrice = 0, lostCapacity = 0, lostStock = 0;
    int lostMarginCapacityCents = 0, lostMarginStockCents = 0;
    int rentPaid = 0, purchases = 0, fees = 0, upgrades = 0, waste = 0;
    std::string verdict, cue;
};
WeekReport weekReport(const Config&, const State&);

// ---- persistence (separate remake namespace, atomic write, validated read) ------
std::string serialize(const State&);
Result<State> parse(const Config&, std::string_view text);
Result<> saveSlot(const Config&, const std::string& dir, int slot, const State&);
Result<State> loadSlot(const Config&, const std::string& dir, int slot);
std::string slotPath(const std::string& dir, int slot);

}  // namespace lt::fest
