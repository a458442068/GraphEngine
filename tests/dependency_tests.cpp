#include "graph_engine/asset/image_decoder.hpp"
#include "graph_engine/meta/json.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace {

struct Settings {
    static constexpr std::string_view persistent_name = "graph_engine.tests.Settings";
    static constexpr std::uint32_t schema_version = 1;
    std::string name;
    std::uint32_t samples = 0;
    std::vector<float> exposure;
};

TEST_CASE("yyjson reflection round trip") {
    const Settings input{"ForwardPbr", 4, {1.0F, 1.25F}};
    const auto text = graph_engine::meta::to_json(input);
    const auto output = graph_engine::meta::from_json<Settings>(text);
    REQUIRE(output.name == input.name);
    REQUIRE(output.samples == input.samples);
    REQUIRE(output.exposure == input.exposure);
}
TEST_CASE("stb decodes source image") {
    const std::vector<std::byte> ppm{
        std::byte{'P'}, std::byte{'6'}, std::byte{'\n'}, std::byte{'1'}, std::byte{' '},
        std::byte{'1'}, std::byte{'\n'}, std::byte{'2'}, std::byte{'5'}, std::byte{'5'},
        std::byte{'\n'}, std::byte{0xff}, std::byte{0x00}, std::byte{0x00}};
    const auto image = graph_engine::asset::decode_image(ppm);
    REQUIRE(image.width == 1);
    REQUIRE(image.height == 1);
    REQUIRE(image.rgba == std::vector<std::uint8_t>{255, 0, 0, 255});
}

} // namespace
