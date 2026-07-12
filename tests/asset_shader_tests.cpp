#include "graph_engine/asset/asset_graph.hpp"
#include "graph_engine/asset/package.hpp"
#include "graph_engine/scene/prefab.hpp"
#include "graph_engine/shader/root_signature.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

TEST_CASE("asset graph resolves hard and soft links") {
    using namespace graph_engine;
    using namespace graph_engine::asset;
    AssetGraph graph;
    const auto assets = graph.add("Assets", {AssetKind::directory, {}, 0});
    const auto material = graph.add("Material", {AssetKind::material, {}, 0}, assets);
    const auto texture = graph.add("Texture", {AssetKind::texture, {}, 0}, assets);
    graph.hard_link(material, texture);
    graph.soft_link(material, "/Assets/Texture");
    REQUIRE(graph.resolve(graph.soft_references().front()) == texture);
}

TEST_CASE("asset packages round trip raw and compressed payloads") {
    using namespace graph_engine;
    using namespace graph_engine::asset;
    const auto uuid = Uuid::random();
    PackageBuilder builder;
    builder.add({uuid, 42, 3, Compression::none, {},
                 {std::byte{1}, std::byte{2}, std::byte{3}}});
    const auto bytes = builder.build();
    const PackageReader reader(bytes);
    REQUIRE(reader.size() == 1);
    const auto payload = reader.payload(uuid);
    REQUIRE(payload.size() == 3);
    REQUIRE(payload[1] == std::byte{2});

    PackageBuilder compressed_builder;
    compressed_builder.add({uuid, 42, 3, Compression::zstd, {},
                            std::vector<std::byte>(4096, std::byte{7})});
    const auto compressed_bytes = compressed_builder.build();
    const auto restored = PackageReader(compressed_bytes).payload(uuid);
    REQUIRE(restored.size() == 4096);
    REQUIRE(restored.back() == std::byte{7});
}

TEST_CASE("prefab composition applies sublayer overrides") {
    using namespace graph_engine::scene;
    PrefabComposer composer;
    composer.add({"base", {}, {{"/World", "", {{"visible", "true"}, {"color", "white"}}}}});
    composer.add({"lighting", {"base"}, {{"/World", "", {{"color", "warm"}}}}});
    const auto scene = composer.compose("lighting");
    REQUIRE(scene.at("/World").at("visible") == "true");
    REQUIRE(scene.at("/World").at("color") == "warm");
}

TEST_CASE("shader graph connections produce root signature bindings") {
    using namespace graph_engine::shader;
    ShaderGraph graph;
    graph.add({"WorldNormal", Stage::fragment, {}, {{"normal", "float3"}},
               {{"Camera", "ConstantBuffer", "PerView"}}, "float3 normal = ...;"});
    graph.add({"Lighting", Stage::fragment, {{"normal", "float3"}}, {{"color", "float3"}},
               {{"Albedo", "Texture2D", "PerMaterial"}}, "float3 color = light(normal);"});
    graph.add({"Output", Stage::fragment, {{"color", "float3"}}, {}, {}, "return color;"});
    const auto program = graph.compile(Stage::fragment);
    REQUIRE(program.connections.size() == 2);
    const auto signature = RootSignatureCompiler{}.compile({program});
    REQUIRE(signature.bindings.size() == 2);
    REQUIRE(signature.bindings[0].set == static_cast<std::uint32_t>(Frequency::view));
    REQUIRE(signature.bindings[0].descriptor == DescriptorKind::constant_buffer);
    REQUIRE(signature.bindings[0].visibility == ShaderVisibility::fragment);
}

} // namespace
