#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace graph_engine::asset {

struct ImageData {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> rgba;
};

[[nodiscard]] ImageData decode_image(std::span<const std::byte> encoded);

} // namespace graph_engine::asset
