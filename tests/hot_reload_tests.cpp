#include "graph_engine/asset/hot_reload.hpp"

#include <catch2/catch_test_macros.hpp>
#include <stdexec/execution.hpp>

#include <filesystem>
#include <fstream>
#include <string>

TEST_CASE("file watcher reports asynchronous modifications") {
    namespace fs = std::filesystem;
    using namespace graph_engine::asset;
    const auto path = fs::temp_directory_path() / "graph_engine_file_watcher_test.txt";
    {
        std::ofstream output(path);
        output << "a";
    }
    FileWatcher watcher;
    watcher.watch(path);
    {
        std::ofstream output(path, std::ios::app);
        output << "bc";
    }
    graph_engine::async::Runtime runtime(1, 1);
    const auto [events] = stdexec::sync_wait(watcher.poll(runtime)).value();
    REQUIRE(events.size() == 1);
    REQUIRE(events[0].change == FileChange::modified);
    fs::remove(path);
    const auto removed = watcher.poll();
    REQUIRE(removed.size() == 1);
    REQUIRE(removed[0].change == FileChange::removed);
}

TEST_CASE("incremental cook includes dependency closure") {
    using namespace graph_engine::asset;
    AssetGraph graph;
    const auto source = graph.add("Source", {AssetKind::texture, "source.png", 0});
    const auto material = graph.add("Material", {AssetKind::material, "material.json", 0});
    const auto scene = graph.add("Scene", {AssetKind::scene, "scene.gltf", 0});
    const auto unrelated = graph.add("Other", {AssetKind::mesh, "other.gltf", 0});
    graph.cook_dependency(material, source);
    graph.cook_dependency(scene, material);
    const auto affected = affected_cook_assets(graph, {source});
    REQUIRE(affected == std::vector{source, material, scene});
    REQUIRE(std::ranges::find(affected, unrelated) == affected.end());
}

TEST_CASE("hot reload executes cook and shader handlers on dependency closure") {
    namespace fs = std::filesystem;
    using namespace graph_engine::asset;
    const auto path = fs::temp_directory_path() / "graph_engine_hot_reload_test.slang";
    { std::ofstream output(path); output << "first"; }
    AssetGraph graph;
    const auto shader = graph.add("Shader", {AssetKind::shader_module, path.string(), 0});
    const auto pipeline = graph.add("Pipeline", {AssetKind::pipeline, "pipeline.json", 0});
    graph.cook_dependency(pipeline, shader);
    HotReloadCoordinator coordinator;
    coordinator.watch(shader, path);
    { std::ofstream output(path, std::ios::app); output << " changed"; }
    graph_engine::async::Runtime runtime(2, 1);
    std::vector<graph_engine::VertexHandle> cooked;
    std::vector<graph_engine::VertexHandle> shaders;
    std::vector<graph_engine::VertexHandle> graphs;
    auto sender = coordinator.reload(runtime, graph, {
        [&](graph_engine::VertexHandle asset, FileChange) { cooked.push_back(asset); },
        [&](graph_engine::VertexHandle asset, FileChange) { shaders.push_back(asset); },
        [&](graph_engine::VertexHandle asset, FileChange) { graphs.push_back(asset); }});
    const auto [report] = stdexec::sync_wait(std::move(sender)).value();
    REQUIRE(report.events == 1);
    REQUIRE(report.affected == 2);
    REQUIRE(report.cooked == 2);
    REQUIRE(report.shader_reloads == 1);
    REQUIRE(report.graph_reloads == 1);
    REQUIRE(cooked == std::vector{shader, pipeline});
    REQUIRE(shaders == std::vector{shader});
    REQUIRE(graphs == std::vector{pipeline});
    fs::remove(path);
}
