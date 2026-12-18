#pragma once

#include <cstdint>
#include <expected>
#include <span>
#include <vector>

namespace lt {

// Decodes the original animation capture, independently of rendering and SDL.
class Replay {
public:
    enum class Error { header, timeline, truncated, compressed, tile };

    [[nodiscard]] static std::expected<Replay, Error> decode(std::vector<std::uint8_t> data);
    [[nodiscard]] std::expected<std::span<const std::uint8_t>, Error> frameAt(double seconds);
    [[nodiscard]] double duration() const { return times_.back() / 1000.0; }
    [[nodiscard]] int width() const { return width_; }
    [[nodiscard]] int height() const { return height_; }

private:
    Replay() = default;
    struct Chunk { std::size_t offset, size; };

    [[nodiscard]] std::expected<void, Error> advance(Chunk chunk);

    int width_ = 0;
    int height_ = 0;
    std::size_t current_ = 0;
    std::vector<std::uint32_t> times_;
    std::vector<Chunk> deltas_;
    std::vector<std::uint8_t> bytes_, base_, pixels_, scratch_;
};

} // namespace lt
