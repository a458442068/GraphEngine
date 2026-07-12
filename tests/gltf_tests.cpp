#include "graph_engine/asset/gltf_importer.hpp"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>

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
