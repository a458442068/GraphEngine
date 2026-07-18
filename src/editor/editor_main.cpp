#include "graph_engine/editor/snapshot.hpp"
#include "graph_engine/render/pbr_pipeline.hpp"

#include <utility>

namespace {

struct EditorModel {
    graph_engine::GraphKernel scene;
    graph_engine::asset::AssetGraph assets;
    graph_engine::asset::ContentGraph content;
    graph_engine::render::ExecutorGraph executors;
    graph_engine::render::PbrPipeline pbr = graph_engine::render::make_pbr_pipeline(1280, 720);
    graph_engine::render::CompiledRenderGraph compiled;
    graph_engine::render::ResourceGraph resources;
    std::vector<graph_engine::shader::Program> programs;
    graph_engine::shader::RootSignature signature;

    EditorModel() {
        const auto world = scene.add_vertex("World");
        (void)scene.add_vertex("Camera", graph_engine::Uuid::random(), world);
        (void)scene.add_vertex("Sun", graph_engine::Uuid::random(), world);
        assets.add("scene.gltf", {graph_engine::asset::AssetKind::scene, "assets/scene.gltf", 0});
        assets.add("pbr.slang", {graph_engine::asset::AssetKind::shader_module,
                                  "shaders/pbr.slang", 0});
        content.add("ScenePackage", {.source_kind = graph_engine::asset::AssetKind::scene,
                                     .package_size = 12'400'000});
        const auto adapter = executors.add("Adapter0",
            {.kind = graph_engine::render::ExecutorKind::adapter});
        const auto device = executors.add("Device0",
            {.kind = graph_engine::render::ExecutorKind::device}, adapter);
        const auto node = executors.add("Node0",
            {.kind = graph_engine::render::ExecutorKind::node}, device);
        executors.add("Graphics", {.kind = graph_engine::render::ExecutorKind::queue,
            .capability = graph_engine::render::QueueCapability::graphics}, node);
        compiled = pbr.graph.compile();
        resources.create("ShadowMap", {.size = 2048ULL * 2048ULL * 4ULL});
        resources.create("HdrColor", {.size = 1280ULL * 720ULL * 8ULL});
        programs.push_back({graph_engine::shader::Stage::fragment, {"ForwardPbr"}, {},
            {{"Camera", "ConstantBuffer", "PerView"},
             {"Albedo", "Texture2D", "PerMaterial"}}, {}});
        signature = graph_engine::shader::RootSignatureCompiler{}.compile(programs);
    }

    [[nodiscard]] graph_engine::editor::EditorSources sources() const {
        return {&scene, &assets, &content, &executors, &pbr.graph, &compiled, &resources,
                &programs, &signature, nullptr};
    }
};

} // namespace

namespace ImGui {

void GraphEngineShowDemoWindow(bool* open) {
    static EditorModel model;
    static graph_engine::editor::EditorState state;
    auto refreshed = graph_engine::editor::snapshot_editor(model.sources());
    refreshed.frame = state.frame;
    state = std::move(refreshed);
    graph_engine::editor::draw_editor(state, open);
}

} // namespace ImGui

#define ShowDemoWindow GraphEngineShowDemoWindow
#include "../../third_party/imgui/examples/example_sdl3_vulkan/main.cpp"
