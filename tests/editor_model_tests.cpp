#include "graph_engine/editor/snapshot.hpp"
#include "graph_engine/render/pbr_pipeline.hpp"

#include <catch2/catch_test_macros.hpp>

TEST_CASE("editor snapshot reads live domain graphs") {
    graph_engine::asset::AssetGraph assets;
    assets.add("Scene", {graph_engine::asset::AssetKind::scene, "scene.gltf", 7});
    auto pbr = graph_engine::render::make_pbr_pipeline(64, 64);
    const auto compiled = pbr.graph.compile();
    graph_engine::shader::Program program{graph_engine::shader::Stage::fragment,
        {"ForwardPbr"}, {}, {{"Camera", "ConstantBuffer", "PerView"}}, {}};
    const std::vector programs{program};
    const auto signature = graph_engine::shader::RootSignatureCompiler{}.compile(programs);
    graph_engine::editor::EditorSources sources;
    sources.assets = &assets;
    sources.render_graph = &pbr.graph;
    sources.compiled = &compiled;
    sources.shader_programs = &programs;
    sources.root_signature = &signature;
    const auto snapshot = graph_engine::editor::snapshot_editor(sources);
    REQUIRE(snapshot.assets.size() == 1);
    REQUIRE(snapshot.assets[0].detail == "scene.gltf");
    REQUIRE(snapshot.passes.size() == 7);
    REQUIRE(snapshot.shader_graph[0].name == "ForwardPbr");
    REQUIRE(snapshot.root_signature[0].name == "Camera");
    REQUIRE(snapshot.diagnostics.size() == 2);
}
