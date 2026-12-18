#include "replay.h"

#include <zlib.h>

#include <algorithm>
#include <cmath>
#include <ranges>
#include <string_view>
#include <utility>

namespace lt {
namespace {
using Bytes = std::span<const std::uint8_t>;
constexpr std::string_view magic = "LTDAYRPL1";
constexpr std::size_t headerSize = magic.size() + 5 * sizeof(std::uint32_t);
constexpr int tileSize = 16;
constexpr int channels = 3;
constexpr std::size_t tileBytes = tileSize * tileSize * channels;
constexpr std::size_t tileRecord = sizeof(std::uint16_t) + tileBytes;

// The record boundary is checked before reading fields. C++26 additionally
// checks individual byte access; the C++23 build uses the same boundary checks.
constexpr std::uint8_t byteAt(Bytes bytes, std::size_t index) {
#if defined(__cpp_lib_span) && __cpp_lib_span >= 202311L
    return bytes.at(index);
#else
    return bytes[index];
#endif
}

constexpr std::uint16_t read16(Bytes bytes) {
    return static_cast<std::uint16_t>(byteAt(bytes, 0) | (byteAt(bytes, 1) << 8));
}

constexpr std::uint32_t read32(Bytes bytes) {
    return static_cast<std::uint32_t>(read16(bytes)) |
           (static_cast<std::uint32_t>(read16(bytes.subspan(2))) << 16);
}
} // namespace

std::expected<Replay, Replay::Error> Replay::decode(std::vector<std::uint8_t> data) {
    const Bytes source{data};
    if (source.size() < headerSize || !std::ranges::equal(source.first(magic.size()), magic)) {
        return std::unexpected(Error::header);
    }
    auto w = read32(source.subspan(9));
    auto h = read32(source.subspan(13));
    auto frames = read32(source.subspan(17));
    auto baseSize = read32(source.subspan(21));
    auto timeSize = read32(source.subspan(25));
    // The format uses 16×16 RGB tiles. Cap dimensions and counts before allocations.
    if (w == 0 || h == 0 || w > 640 || h > 480 || w % tileSize || h % tileSize ||
        frames == 0 || frames > 100'000 || timeSize != frames * sizeof(std::uint32_t)) {
        return std::unexpected(Error::header);
    }
    auto payload = source.subspan(headerSize);
    if (payload.size() < timeSize || payload.size() - timeSize < baseSize) return std::unexpected(Error::truncated);

    Replay replay;
    replay.width_ = static_cast<int>(w);
    replay.height_ = static_cast<int>(h);
    replay.times_.reserve(frames);
    for (std::size_t i = 0; i < timeSize; i += sizeof(std::uint32_t)) {
        replay.times_.push_back(read32(payload.subspan(i)));
    }
    if (!std::ranges::is_sorted(replay.times_)) return std::unexpected(Error::timeline);

    const auto base = payload.subspan(timeSize, baseSize);
    replay.base_.resize(w * h * channels);
    auto decodedSize = static_cast<uLongf>(replay.base_.size());
    if (uncompress(replay.base_.data(), &decodedSize, base.data(), base.size()) != Z_OK ||
        decodedSize != replay.base_.size()) return std::unexpected(Error::compressed);
    replay.pixels_ = replay.base_;

    std::size_t offset = headerSize + static_cast<std::size_t>(timeSize) + baseSize;
    replay.deltas_.reserve(frames - 1);
    for (std::uint32_t i = 1; i < frames; ++i) {
        const auto rest = source.subspan(offset);
        if (rest.size() < sizeof(std::uint32_t)) return std::unexpected(Error::truncated);
        const auto size = read32(rest);
        offset += sizeof(std::uint32_t);
        if (size > source.size() - offset) return std::unexpected(Error::truncated);
        replay.deltas_.push_back({offset, size});
        offset += size;
    }
    replay.scratch_.resize(sizeof(std::uint16_t) + (w / tileSize) * (h / tileSize) * tileRecord);
    replay.bytes_ = std::move(data);
    return replay;
}

std::expected<void, Replay::Error> Replay::advance(Chunk chunk) {
    const auto encoded = Bytes{bytes_}.subspan(chunk.offset, chunk.size);
    auto decodedSize = static_cast<uLongf>(scratch_.size());
    if (uncompress(scratch_.data(), &decodedSize, encoded.data(), encoded.size()) != Z_OK) {
        return std::unexpected(Error::compressed);
    }
    const auto delta = Bytes{scratch_}.first(decodedSize);
    if (delta.size() < sizeof(std::uint16_t)) return std::unexpected(Error::tile);
    const auto count = read16(delta);
    const auto records = delta.subspan(sizeof(std::uint16_t));
    if (records.size() != static_cast<std::size_t>(count) * tileRecord) return std::unexpected(Error::tile);

    const int cols = width_ / tileSize;
    const int tiles = cols * (height_ / tileSize);
    // Validate before touching the previous frame, so a failed seek leaves it intact.
    for (auto record : records | std::views::chunk(tileRecord)) {
        if (read16(record) >= tiles) return std::unexpected(Error::tile);
    }
    for (auto record : records | std::views::chunk(tileRecord)) {
        const int tile = read16(record);
        const int x = (tile % cols) * tileSize;
        const int y = (tile / cols) * tileSize;
        for (int row = 0; row < tileSize; ++row) {
            const auto rgb = Bytes{record}.subspan(sizeof(std::uint16_t) + row * tileSize * channels,
                                           tileSize * channels);
            const auto start = static_cast<std::size_t>(((y + row) * width_ + x) * channels);
            std::ranges::copy(rgb, pixels_.begin() + start);
        }
    }
    return {};
}

std::expected<std::span<const std::uint8_t>, Replay::Error> Replay::frameAt(double seconds) {
    if (std::isnan(seconds)) return std::unexpected(Error::timeline);
    const auto ms = static_cast<std::uint32_t>(std::lround(std::clamp(seconds, 0.0, duration()) * 1000.0));
    const auto next = std::ranges::upper_bound(times_, ms);
    const auto index = next == times_.begin() ? 0 : static_cast<std::size_t>(next - times_.begin() - 1);
    if (index < current_) {
        pixels_ = base_;
        current_ = 0;
    }
    while (current_ < index) {
        if (auto result = advance(deltas_[current_]); !result) return std::unexpected(result.error());
        ++current_;
    }
    return Bytes{pixels_};
}

} // namespace lt
