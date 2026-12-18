#pragma once

#include "game.h"

#include <expected>
#include <filesystem>
#include <iosfwd>

namespace lt {

struct SaveHeader { std::string name; int day = 1; double cash = 0; };
enum class SaveError { io, unsupportedVersion, invalid };

[[nodiscard]] bool writeSave(std::ostream& out, const GameState& state);
[[nodiscard]] std::expected<GameState, SaveError> readSave(std::istream& in);
[[nodiscard]] bool saveGame(const std::filesystem::path& path, const GameState& state);
[[nodiscard]] std::expected<GameState, SaveError> loadGame(const std::filesystem::path& path);
[[nodiscard]] std::expected<SaveHeader, SaveError> loadSaveHeader(const std::filesystem::path& path);

} // namespace lt
