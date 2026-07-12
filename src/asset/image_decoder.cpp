#include "graph_engine/asset/image_decoder.hpp"

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#include <stdexcept>

namespace graph_engine::asset {

ImageData decode_image(std::span<const std::byte> encoded) {
    int width = 0;
    int height = 0;
    int channels = 0;
    auto* pixels = stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(encoded.data()),
                                         static_cast<int>(encoded.size()), &width, &height, &channels, 4);
    if (!pixels) throw std::runtime_error(stbi_failure_reason());
    ImageData result{width, height,
                     std::vector<std::uint8_t>(pixels, pixels + static_cast<std::size_t>(width) * height * 4)};
    stbi_image_free(pixels);
    return result;
}

} // namespace graph_engine::asset
