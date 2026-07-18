#include "graph_engine/asset/production_reload.hpp"
#include "graph_engine/editor/snapshot.hpp"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>

namespace {

void write_source(const std::filesystem::path& path, std::string_view source) {
    std::ofstream output(path);
    output << source;
}

} // namespace

TEST_CASE("production shader reload publishes atomically and retains the previous revision") {
    namespace fs = std::filesystem;
    using namespace graph_engine::asset;
    const auto path = fs::temp_directory_path() / "graph_engine_production_reload.slang";
    constexpr auto valid = R"(
        [shader("compute")]
        [numthreads(1, 1, 1)]
        void main(uint3 id : SV_DispatchThreadID) {}
    )";
    write_source(path, valid);

    AssetGraph graph;
    const auto shader = graph.add("ReloadShader", {AssetKind::shader_module, path.string(), 0});
    ProductionReloadService service(graph);
    auto handlers = service.handlers();
    handlers.cook(shader, FileChange::modified);
    REQUIRE_FALSE(service.cooked(shader));
    handlers.shader(shader, FileChange::modified);
    const auto first = service.shader_snapshot(shader);
    const auto& first_cook = first.cooked;
    const auto& first_shader = first.shader;
    REQUIRE(first_cook);
    REQUIRE(first_shader);
    REQUIRE(first_cook->revision == first_shader->revision);
    REQUIRE(first_shader->spirv.front() == 0x07230203U);

    write_source(path, "this is not valid Slang");
    handlers.cook(shader, FileChange::modified);
    REQUIRE_THROWS(handlers.shader(shader, FileChange::modified));
    REQUIRE(service.cooked(shader) == first_cook);
    REQUIRE(service.shader(shader) == first_shader);
    const auto diagnostics = service.diagnostics();
    REQUIRE_FALSE(diagnostics.back().success);
    REQUIRE(diagnostics.back().stage == ReloadStage::shader);

    const auto editor_diagnostics = service.editor_diagnostics();
    graph_engine::editor::EditorSources sources;
    sources.diagnostics = &editor_diagnostics;
    const auto snapshot = graph_engine::editor::snapshot_editor(sources);
    REQUIRE(snapshot.diagnostics.back().find("previous shader and Cook artifacts retained") !=
            std::string::npos);

    write_source(path, std::string(valid) + "\n// repaired revision\n");
    handlers.cook(shader, FileChange::modified);
    handlers.shader(shader, FileChange::modified);
    const auto repaired = service.shader_snapshot(shader);
    REQUIRE(repaired.cooked != first_cook);
    REQUIRE(repaired.shader != first_shader);
    REQUIRE(repaired.cooked->revision == repaired.shader->revision);
    REQUIRE(repaired.cooked->revision > first_cook->revision);
    fs::remove(path);
}
