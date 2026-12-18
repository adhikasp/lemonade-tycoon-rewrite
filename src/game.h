#pragma once

#include "data.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace lt {

inline constexpr std::size_t historyLimit = 60;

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
    std::array<int, 3> recipe{4, 2, 2};   // lemons, sugar, ice per pitcher
    double price = 1.00;
    std::array<int, NKINDS> inv{24, 24, 50, 75};  // lemons, sugar, ice, cups
    std::array<bool, upgrades().size()> owned{};
    std::array<bool, staffDefs().size()> staff{};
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

    uint32_t rnd();
    double rnd01();
    double rndRange(double a, double b);
    void seed(uint64_t s);
    void reset(const std::string& name, uint64_t seedVal = 0);
    double sumDemandMul() const;
    double sumMissReduce() const;
    double lemonYieldBonus() const;
    double iceSaveFrac() const;
    double meltFrac() const;
    bool hasIceMaker() const;
    double qualityBonus() const;
    double dailyWages() const;
    double cupsPerPitcher() const;
    double icePerPitcher() const;
    double costPerCup() const;
    double taste(int atTemp) const;
    int tasteStars() const;
    bool canAfford(double priceTag) const;
    bool buyPack(int kind, int packIdx);
    bool buyUpgrade(int idx);
    bool toggleStaff(int idx);
    bool setLocation(int idx);
    int producibleCups() const;
    void rollTomorrow();
    double tempMul(int t) const;
    double weatherMul(int w) const;
    double expectedCustomers() const;
    double missRateBase() const;
    DayResult runDay();
    void advanceDay();
    bool bankrupt() const;
};

} // namespace lt
