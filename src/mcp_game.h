#pragma once
#include "game.h"
#include "mcp_festival.h"
#include <functional>
#include <string_view>
#include <utility>

namespace lt::mcp {
enum class Phase { title, setup, planning, animation, results, bankrupt };

// Only the game shell may transition screens or write a selected save.
// Purchases, stock, weather and scoring still use the original GameState.
struct GamePort {
    GameState& state;
    std::function<Phase()> phase;
    std::function<bool(std::string_view, std::uint64_t)> newCareer;
    std::function<bool(int)> loadSlot;
    std::function<bool()> save;
    std::function<void()> sell;
    std::function<void()> nextMorning;
    FestivalPort* festival = nullptr;   // optional Festival Week tools; Classic tools are unchanged
};
class GameProtocol {
public:
    explicit GameProtocol(GamePort port) : port_(std::move(port)) {}
    [[nodiscard]] std::string reply(std::string_view request);
private:
    GamePort port_;
};
}
