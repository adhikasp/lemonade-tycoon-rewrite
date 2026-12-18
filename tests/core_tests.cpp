#include "game.h"
#include "replay.h"
#include "save.h"

#include <zlib.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <print>
#include <sstream>
#include <stdexcept>
#include <string_view>

namespace {
using namespace lt;

void check(bool pass, std::string_view why) {
    if (!pass) throw std::runtime_error(std::string(why));
}

bool near(double a, double b) { return std::abs(a - b) < 1e-8; }

void rules() {
    GameState state, twin;
    state.reset("Test", 20261218);
    twin.reset("Test", 20261218);
    check(state.valid && state.day == 1 && near(state.cash, 50.0), "new campaign");
    check(!state.buyPack(-1, 0) && !state.buyPack(CUPS, 2) && near(state.cash, 50.0),
          "invalid and over-cap purchases do not spend cash");
    check(!state.setLocation(9) && state.location == 0, "rent is checked before moving");
    check(state.buyPack(LEMONS, 1) && state.inv[LEMONS] == 48 && near(state.cash, 42.80),
          "correct purchase quantity and price");
    check(twin.buyPack(LEMONS, 1), "same purchase on twin");
    const auto a = state.runDay();
    const auto b = twin.runDay();
    check(a.sold == b.sold && a.missed == b.missed && near(a.cashAfter, b.cashAfter) &&
          state.rngState == twin.rngState, "same seed yields same day");
    check(a.sold + a.missed == a.customers && state.inv[ICE] == 0 &&
          near(a.earnings, a.revenue - a.stockUsed - a.stockLost - a.rent - a.wages - a.marketing),
          "day balances customers, ice and ledger");
    const auto forecast = state.nextTemp;
    state.advanceDay();
    check(state.day == 2 && state.temp == forecast, "results advance the forecast");
    for (std::size_t i = 0; i <= historyLimit; ++i) { state.runDay(); state.advanceDay(); }
    check(state.history.size() == historyLimit && state.history.back().day == state.day - 1, "bounded history");
    GameState broke;
    broke.reset("Broke", 7);
    check(broke.setLocation(1) && broke.buyUpgrade(0), "set up forced bankruptcy");
    broke.inv.fill(0);
    check(near(broke.runDay().cashAfter, -9.99) && broke.bankrupt(), "bankruptcy rules");
}

void saves(const char* fixture) {
    std::ifstream in(fixture, std::ios::binary);
    check(static_cast<bool>(in), "open C++17 fixture");
    const std::string original{std::istreambuf_iterator<char>(in), {}};
    std::istringstream bytes(original);
    auto old = readSave(bytes);
    check(old && old->valid && old->company == "Lemon Co" && old->day == 31 && old->history.size() == 30 &&
          near(old->cash, 110.16), "read old campaign values");
    std::ostringstream out;
    check(writeSave(out, *old) && out.str() == original, "version 1 re-encodes byte for byte");
    auto header = loadSaveHeader(fixture);
    check(header && header->name == old->company && header->day == old->day, "read slot summary");

    auto parse = [](const std::string& s) { std::istringstream in(s); return readSave(in); };
    auto edited = [&](std::string_view from, std::string_view to) {
        auto s = original;
        s.replace(s.find(from), from.size(), to);
        return parse(s);
    };
    auto version = edited("lt-native-save 1", "lt-native-save 2");
    check(!version && version.error() == SaveError::unsupportedVersion, "unsupported version");
    check(!edited("location 0", "location 99"), "invalid location is not loaded");
    check(!edited("history 30", "history 999999999"), "invalid history count rejected before allocation");
    check(!edited("marketing 0", "marketing 99"), "invalid marketing is not loaded");
    check(!parse(original.substr(0, original.find("history 30") + 15)), "truncated save rejected");
    std::string crlf;
    for (char c : original) { if (c == '\n') crlf += '\r'; crlf += c; }
    check(parse(crlf).has_value(), "CRLF version 1 save accepted");
}

using Bytes = std::vector<std::uint8_t>;
void append32(Bytes& bytes, std::uint32_t value) {
    for (int byte = 0; byte < 4; ++byte) bytes.push_back(static_cast<std::uint8_t>(value >> (byte * 8)));
}
Bytes compressBytes(const Bytes& plain) {
    Bytes packed(compressBound(plain.size()));
    auto size = static_cast<uLongf>(packed.size());
    check(compress(packed.data(), &size, plain.data(), plain.size()) == Z_OK, "compress fixture");
    packed.resize(size);
    return packed;
}
Bytes makeReplay(int tile, int nextTime = 100) {
    constexpr std::string_view tag = "LTDAYRPL1";
    Bytes out(tag.begin(), tag.end());
    auto base = compressBytes(Bytes(16 * 16 * 3, 1));
    Bytes delta(4 + 16 * 16 * 3, 8);
    delta[0] = 1; delta[1] = 0; delta[2] = static_cast<std::uint8_t>(tile); delta[3] = 0;
    auto packed = compressBytes(delta);
    for (auto field : {16u, 16u, 2u, static_cast<unsigned>(base.size()), 8u, 0u, static_cast<unsigned>(nextTime)}) {
        append32(out, field);
    }
    out.append_range(base);
    append32(out, packed.size());
    out.append_range(packed);
    return out;
}

void replay() {
    auto result = Replay::decode(makeReplay(0));
    check(result && result->width() == 16 && near(result->duration(), 0.1), "decode tiny replay");
    const auto hasColor = [&](double t, int color) {
        auto frame = result->frameAt(t);
        return frame && std::ranges::all_of(*frame, [color](auto p) { return p == color; });
    };
    check(hasColor(0, 1) && hasColor(0.05, 1) && hasColor(0.1, 8) && hasColor(60, 8) && hasColor(0, 1),
          "timeline selection, clamping, tile decode and reverse seek");
    auto bad = Replay::decode(makeReplay(8));
    check(bad.has_value(), "open lazy fixture with invalid second frame");
    auto failed = bad->frameAt(0.1);
    check(!failed && failed.error() == Replay::Error::tile && (*bad->frameAt(0))[0] == 1,
          "bad tile leaves prior image intact");
    auto bytes = makeReplay(0);
    bytes.pop_back();
    check(!Replay::decode(bytes), "reject truncated frame chunk");
    bytes.clear();
    check(!Replay::decode(bytes), "reject missing header");
}
} // namespace

int main(int argc, char** argv) {
    try {
        check(argc >= 2, "test name required");
        const std::string_view test = argv[1];
        if (test == "rules") rules();
        else if (test == "saves" && argc == 3) saves(argv[2]);
        else if (test == "replay") replay();
        else throw std::runtime_error("unknown test case");
        std::println("PASS {}", test);
        return 0;
    } catch (const std::exception& e) {
        std::println(stderr, "FAIL: {}", e.what());
        return 1;
    }
}
