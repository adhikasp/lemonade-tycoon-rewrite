#include "save.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <ranges>
#include <string_view>
#include <utility>

namespace lt {
namespace {

constexpr std::string_view magic = "lt-native-save";
constexpr int version = 1;

template <typename... Fields>
bool readField(std::istream& in, std::string_view name, Fields&... fields) {
    std::string label;
    return (in >> label) && label == name && static_cast<bool>((in >> ... >> fields));
}

bool newline(std::istream& in) {
    if (in.peek() == '\r') in.get();
    return in.get() == '\n';
}

std::expected<GameState, SaveError> readPrefix(std::istream& in) {
    int fileVersion = 0;
    if (!readField(in, magic, fileVersion)) return std::unexpected(SaveError::invalid);
    if (fileVersion != version) return std::unexpected(SaveError::unsupportedVersion);

    GameState s;
    std::size_t nameBytes = 0;
    if (!readField(in, "company", nameBytes) || nameBytes > 256 || !newline(in)) {
        return std::unexpected(SaveError::invalid);
    }
    s.company.resize(nameBytes);
    if (!in.read(s.company.data(), static_cast<std::streamsize>(nameBytes)) ||
        s.company.find_first_of("\r\n") != std::string::npos || !newline(in) ||
        !readField(in, "day", s.day) || !readField(in, "cash", s.cash) ||
        !readField(in, "location", s.location) || !readField(in, "price", s.price) ||
        s.day < 1 || !std::isfinite(s.cash) || !std::isfinite(s.price) ||
        s.location < 0 || static_cast<std::size_t>(s.location) >= locations().size()) {
        return std::unexpected(SaveError::invalid);
    }
    return s;
}

template <std::size_t N>
bool readFlags(std::istream& in, std::string_view label, std::array<bool, N>& flags) {
    std::string tag;
    if (!(in >> tag) || tag != label) return false;
    for (auto& flag : flags) {
        int v = 0;
        if (!(in >> v) || (v != 0 && v != 1)) return false;
        flag = v != 0;
    }
    return true;
}

bool readHistory(std::istream& in, std::vector<DayResult>& history) {
    std::size_t count = 0;
    if (!readField(in, "history", count) || count > historyLimit) return false;
    history.resize(count);
    for (auto& r : history) {
        int record = 0;
        if (!(in >> r.day >> r.weather >> r.temp >> r.customers >> r.missed >> r.sold >> r.price
                 >> r.revenue >> r.stockUsed >> r.stockLost >> r.rent >> r.wages >> r.marketing
                 >> r.earnings >> r.meltedIce >> r.satisfaction >> record >> r.cashAfter)
            || r.weather < 0 || r.weather > 3 || (record != 0 && record != 1)) return false;
        r.record = record != 0;
    }
    return true;
}
} // namespace

bool writeSave(std::ostream& out, const GameState& s) {
    out.precision(10);
    out << magic << ' ' << version << '\n';
    out << "company " << s.company.size() << '\n' << s.company << '\n';
    out << "day " << s.day << " cash " << s.cash << " location " << s.location << " price " << s.price << '\n';
    out << "recipe";
    for (int amount : s.recipe) out << ' ' << amount;
    out << "\ninv";
    for (int amount : s.inv) out << ' ' << amount;
    out << "\nmarketing " << s.marketing << " satisfaction " << s.satisfaction << " popularity " << s.popularity << '\n';
    out << "bestProfit " << s.bestProfit << " temp " << s.temp << " weather " << s.weather << '\n';
    out << "nextTemp " << s.nextTemp << " nextWeather " << s.nextWeather << '\n';
    out << "totals " << s.daysInBusiness << ' ' << s.totalRevenue << ' ' << s.totalSpend << '\n';
    out << "rng " << s.rngState << "\nowned";
    for (bool owns : s.owned) out << ' ' << static_cast<int>(owns);
    out << "\nstaff";
    for (bool hired : s.staff) out << ' ' << static_cast<int>(hired);
    out << "\nhistory " << s.history.size() << '\n';
    for (const auto& r : s.history) {
        out << r.day << ' ' << r.weather << ' ' << r.temp << ' ' << r.customers << ' ' << r.missed << ' '
            << r.sold << ' ' << r.price << ' ' << r.revenue << ' ' << r.stockUsed << ' ' << r.stockLost << ' '
            << r.rent << ' ' << r.wages << ' ' << r.marketing << ' ' << r.earnings << ' ' << r.meltedIce << ' '
            << r.satisfaction << ' ' << static_cast<int>(r.record) << ' ' << r.cashAfter << '\n';
    }
    return static_cast<bool>(out);
}

std::expected<GameState, SaveError> readSave(std::istream& in) {
    auto parsed = readPrefix(in);
    if (!parsed) return parsed;
    auto& s = *parsed;
    if (!readField(in, "recipe", s.recipe[0], s.recipe[1], s.recipe[2]) ||
        !readField(in, "inv", s.inv[0], s.inv[1], s.inv[2], s.inv[3]) ||
        !readField(in, "marketing", s.marketing) || !readField(in, "satisfaction", s.satisfaction) ||
        !readField(in, "popularity", s.popularity) || !readField(in, "bestProfit", s.bestProfit) ||
        !readField(in, "temp", s.temp) || !readField(in, "weather", s.weather) ||
        !readField(in, "nextTemp", s.nextTemp) || !readField(in, "nextWeather", s.nextWeather) ||
        !readField(in, "totals", s.daysInBusiness, s.totalRevenue, s.totalSpend) ||
        !readField(in, "rng", s.rngState) || !readFlags(in, "owned", s.owned) ||
        !readFlags(in, "staff", s.staff) || !readHistory(in, s.history) ||
        s.marketing < 0 || static_cast<std::size_t>(s.marketing) >= marketingTiers().size() ||
        s.weather < 0 || s.weather > 3 || s.nextWeather < 0 || s.nextWeather > 3 || s.rngState == 0 ||
        !std::ranges::all_of(s.recipe, [](int value) { return value >= 0 && value <= 10; })) {
        return std::unexpected(SaveError::invalid);
    }
    for (auto [i, amount] : s.inv | std::views::enumerate) {
        if (amount < 0 || amount > supplies()[i].cap) return std::unexpected(SaveError::invalid);
    }
    s.valid = true;
    return parsed;
}

bool saveGame(const std::filesystem::path& path, const GameState& s) {
    std::ofstream out(path);
    if (!out || !writeSave(out, s)) return false;
    out.close();
    return static_cast<bool>(out);
}

std::expected<GameState, SaveError> loadGame(const std::filesystem::path& path) {
    std::ifstream in(path);
    if (!in) return std::unexpected(SaveError::io);
    return readSave(in);
}

std::expected<SaveHeader, SaveError> loadSaveHeader(const std::filesystem::path& path) {
    std::ifstream in(path);
    if (!in) return std::unexpected(SaveError::io);
    return readPrefix(in).transform([](GameState s) {
        return SaveHeader{std::move(s.company), s.day, s.cash};
    });
}

} // namespace lt
