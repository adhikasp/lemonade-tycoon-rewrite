// data.h — static game data for Lemonade Tycoon (native rewrite).
// Values calibrated against the original 2002 Hexacto PC release (see docs/REVERSE_ENGINEERING.md).
#pragma once
#include <array>

namespace lt {

constexpr int W = 640, H = 480;

// ---- Supplies -------------------------------------------------------------
enum SupplyKind { LEMONS = 0, SUGAR = 1, ICE = 2, CUPS = 3, NKINDS = 4 };

struct Pack { int qty; double price; };
struct SupplyDef {
    const char* name;
    const char* spriteKey;  // leading index in assets/sprites/
    int cap;
    double unitCost;        // valuation of one unit when used/lost
    std::array<Pack, 3> packs;
};

inline constexpr std::array<SupplyDef, 4> suppliesData{{
        {"Lemons", "013", 96, 0.20, {{{12, 4.80}, {24, 7.20}, {48, 9.60}}}},
        {"Sugar", "014", 96, 0.35, {{{12, 4.80}, {20, 7.00}, {50, 15.00}}}},
        {"Ice", "015", 500, 0.015, {{{50, 1.00}, {200, 3.00}, {500, 5.00}}}},
        {"Cups", "016", 200, 0.02, {{{75, 1.00}, {225, 2.35}, {400, 3.75}}}},
}};

constexpr const auto& supplies() noexcept { return suppliesData; }

// ---- Upgrades (13, original names and prices) ------------------------------
struct UpgradeDef {
    const char* name;
    double price;
    const char* effect;   // human readable
    double demandMul;     // multiplier on customers
    double missReduce;    // absolute reduction of missed-sale rate
    double meltFrac;      // fraction of leftover ice that melts (1.0 = all)
    double iceSave;       // fraction of ice saved per pitcher
    double lemonYield;    // extra cups per lemon
    bool freeIce;         // +100 ice every morning
};

inline constexpr std::array<UpgradeDef, 13> upgradesData{{
        {"High Output Citrus Juicer", 49.99, "+25% cups per lemon", 0.0, 0.0, 0.0, 0.0, 0.25, false},
        {"ShadeMaker 3000 Canopy", 129.99, "Ice melts 50% slower", 0.0, 0.0, 0.5, 0.0, 0.0, false},
        {"Miracle 9000 Power Juicer", 149.99, "+10% demand, better taste", 0.10, 0.0, 0.0, 0.0, 0.0, false},
        {"EZserve Cash Register", 249.99, "Fewer missed sales", 0.0, 0.06, 0.0, 0.0, 0.0, false},
        {"Mr. Fridge", 249.99, "Keeps 75% of ice overnight", 0.0, 0.0, 0.75, 0.0, 0.0, false},
        {"Ice-O-Matic Ice Dispenser", 399.99, "Uses 25% less ice", 0.0, 0.0, 0.0, 0.25, 0.0, false},
        {"Classic Stand", 449.99, "+10% demand, +taste", 0.10, 0.0, 0.0, 0.0, 0.0, false},
        {"High-Five Sound System", 799.99, "+15% demand", 0.15, 0.0, 0.0, 0.0, 0.0, false},
        {"Lemon Stand", 999.99, "+15% demand", 0.15, 0.0, 0.0, 0.0, 0.0, false},
        {"Bright Lights Neon System", 1249.99, "+20% demand", 0.20, 0.0, 0.0, 0.0, 0.0, false},
        {"Take2 Lemonade Dispenser", 1599.99, "Fewer missed sales, +5% demand", 0.05, 0.05, 0.0, 0.0, 0.0, false},
        {"High Output Automatic Ice Maker", 2099.99, "+100 free ice daily", 0.0, 0.0, 0.0, 0.0, 0.0, true},
        {"Castle Stand", 9999.99, "+100% demand, +taste", 1.00, 0.0, 0.0, 0.0, 0.0, false},
}};

constexpr const auto& upgrades() noexcept { return upgradesData; }

// ---- Staff -----------------------------------------------------------------
struct StaffDef { const char* name; const char* spriteKey; double wage; const char* effect; double demandMul; double missReduce; };
inline constexpr std::array<StaffDef, 2> staffDefsData{{
        {"Martine the Cashier", "060", 60.00, "Serves faster: fewer missed sales", 0.0, 0.08},
        {"Simon The Lemon", "057", 80.00, "Mascot: +10% customers", 0.10, 0.0},
}};

constexpr const auto& staffDefs() noexcept { return staffDefsData; }

// ---- Locations (10, original names/rents) ----------------------------------
struct LocationDef { const char* name; const char* spriteKey; double rent; double traffic; const char* blurb; };
inline constexpr std::array<LocationDef, 10> locationsData{{
        {"Suburbs", "100", 0, 1.00, "Quiet street, no rent"},
        {"Park", "026", 10, 1.80, "Joggers and families"},
        {"Downtown", "081", 30, 3.80, "Office lunch crowd"},
        {"Train Station", "106", 30, 3.60, "Commuters on the go"},
        {"Beach", "010", 40, 4.60, "Great on hot days"},
        {"Mall", "058", 50, 5.60, "Steady foot traffic"},
        {"Marina", "061", 50, 5.20, "Breezy waterfront"},
        {"Old Square", "111", 100, 10.00, "Historic, busy"},
        {"Magic Gardens", "082", 100, 9.50, "Tourists everywhere"},
        {"Hexa-Stad", "095", 150, 15.00, "Big crowds, big rent"},
}};

constexpr const auto& locations() noexcept { return locationsData; }

// ---- Marketing tiers -------------------------------------------------------
struct MarketingTier { const char* label; double cost; double boost; };
inline constexpr std::array<MarketingTier, 4> marketingTiersData{{
        {"None", 0, 0.0}, {"Flyers $10", 10, 0.12}, {"Banner $25", 25, 0.28}, {"Radio $50", 50, 0.50},
}};

constexpr const auto& marketingTiers() noexcept { return marketingTiersData; }

// ---- Weather ---------------------------------------------------------------
inline constexpr const char* weatherName(int w) {
    constexpr std::array n{"Sunny", "Hot", "Cloudy", "Rainy"};
    return n[w & 3];
}

}  // namespace lt
