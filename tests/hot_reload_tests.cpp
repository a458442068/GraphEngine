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
