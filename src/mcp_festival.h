#pragma once
// Festival Week MCP tools (`festival_*`). The envelope, schema validation and
// Classic tools live in mcp_game.cpp; this file only maps tools onto the
// festival engine and never exposes the realized random stream.
#include "festival.h"
#include <json/json.h>
#include <expected>
#include <functional>
#include <string>

namespace lt::mcp {
inline constexpr const char* festivalSchema = "festival-week/1";

struct FestivalPort {
    fest::Config& cfg;
    fest::State& state;
    std::function<bool()> active;                 // a remake career is on screen
    std::function<bool(std::uint64_t)> start;     // new week in the first unused remake slot
    std::function<bool()> save;                   // write the active remake slot
    std::function<void()> touched;                // tell the shell to redraw / reselect screens
};

Json::Value festivalTools();
bool isFestivalTool(const std::string& name);
std::expected<Json::Value, std::string> callFestival(FestivalPort&, const std::string& name, const Json::Value& args);
}
