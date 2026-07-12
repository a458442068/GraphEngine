#include "graph_engine/asset/gltf_importer.hpp"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <cstddef>

#ifndef GRAPH_ENGINE_SOURCE_DIR
#error GRAPH_ENGINE_SOURCE_DIR must be defined
#endif

TEST_CASE("minimal glTF imports into the asset graph") {
    using namespace graph_engine::asset;
    const auto path = std::filesystem::path(GRAPH_ENGINE_SOURCE_DIR) / "tests/data/minimal.gltf";
    GltfImporter importer;
    const auto summary = importer.inspect(path);
    REQUIRE(summary.scenes == 1);
    REQUIRE(summary.nodes == 0);
    AssetGraph graph;
    const auto root = graph.add("Assets", {AssetKind::directory, {}, 0});
    const auto scene = importer.import(path, graph, root);
    REQUIRE(graph.graph().path(scene) == "/Assets/minimal");
}

TEST_CASE("glTF accessors and images produce aligned upload commands") {
    using namespace graph_engine::asset;
    const auto path = std::filesystem::path(GRAPH_ENGINE_SOURCE_DIR) / "tests/data/triangle.gltf";
    GltfImporter importer;
    const auto scene = importer.load_scene(path);
    REQUIRE(scene.primitives.size() == 1);
    REQUIRE(scene.primitives[0].vertices.size() == 3);
    REQUIRE(scene.primitives[0].vertices[1].position[0] == 1.0F);
    REQUIRE(scene.primitives[0].vertices[2].texcoord[1] == 1.0F);
    REQUIRE(scene.primitives[0].indices == std::vector<std::uint32_t>{0, 1, 2});
    REQUIRE(scene.primitives[0].material == 0);
    REQUIRE(scene.images.size() == 1);
    REQUIRE(scene.images[0].width == 1);
    REQUIRE(scene.images[0].height == 1);

    const auto upload = importer.make_upload_batch(scene);
    REQUIRE(upload.commands.size() == 3);
    REQUIRE(upload.commands[0].target == UploadTarget::vertex_buffer);
    REQUIRE(upload.commands[1].target == UploadTarget::index_buffer);
    REQUIRE(upload.commands[2].target == UploadTarget::image);
    for (const auto& command : upload.commands) REQUIRE(command.source_offset % 16 == 0);
    REQUIRE(upload.commands[2].width == 1);
    REQUIRE(upload.commands[2].height == 1);
    REQUIRE(upload.commands[2].size == 4);
}
