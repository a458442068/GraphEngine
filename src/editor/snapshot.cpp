#include "graph_engine/editor/snapshot.hpp"

#include <string>

namespace graph_engine::editor {
namespace {

const char* asset_kind(asset::AssetKind kind) {
    using enum asset::AssetKind;
    switch (kind) {
    case directory: return "Directory"; case scene: return "Scene"; case prefab: return "Prefab";
    case mesh: return "Mesh"; case material: return "Material"; case texture: return "Texture";
    case shader_module: return "Shader Module"; case shader_graph: return "Shader Graph";
    case root_signature_graph: return "Root Signature";
    case render_dependency_graph: return "Render Graph"; case render_queue_graph: return "Render Queue";
    case pipeline: return "Pipeline";
    }
    return "Unknown";
}

const char* queue_name(render::QueueCapability capability) {
    using enum render::QueueCapability;
    switch (capability) {
    case none: return "None"; case graphics: return "Graphics"; case compute: return "Compute";
    case transfer: return "Transfer"; case present: return "Present";
    }
    return "Unknown";
}

const char* stage_name(shader::Stage stage) {
    switch (stage) {
    case shader::Stage::vertex: return "Vertex";
    case shader::Stage::fragment: return "Fragment";
    case shader::Stage::compute: return "Compute";
    }
    return "Unknown";
}

} // namespace

EditorState snapshot_editor(const EditorSources& sources) {
    EditorState result;
    if (sources.scene) for (const auto vertex : sources.scene->vertices())
        result.scene.push_back({std::string(sources.scene->name(vertex)), "Node", sources.scene->path(vertex)});
    if (sources.assets) for (const auto vertex : sources.assets->graph().vertices()) {
        const auto record = sources.assets->graph().component<asset::AssetRecord>(vertex);
        result.assets.push_back({std::string(sources.assets->graph().name(vertex)), asset_kind(record.kind),
                                 record.source_path});
    }
    if (sources.content) for (const auto vertex : sources.content->graph().vertices()) {
        const auto record = sources.content->graph().component<asset::ContentRecord>(vertex);
        result.content.push_back({std::string(sources.content->graph().name(vertex)),
            record.residency == asset::Residency::cpu ? "CPU" : "Device",
            std::to_string(record.package_size) + " bytes"});
    }
    if (sources.executors) for (const auto vertex : sources.executors->kernel().vertices()) {
        const auto record = sources.executors->kernel().component<render::ExecutorNode>(vertex);
        result.executors.push_back({std::string(sources.executors->kernel().name(vertex)),
            record.kind == render::ExecutorKind::queue ? "Queue" : "Executor",
            record.kind == render::ExecutorKind::queue ? queue_name(record.capability) :
                sources.executors->kernel().path(vertex)});
    }
    if (sources.compiled && sources.render_graph) for (const auto pass : sources.compiled->schedule) {
        const auto& value = sources.render_graph->get_pass(pass);
        result.passes.push_back({value.name, queue_name(value.queue), 0.0F, 0.0F});
    }
    if (sources.resources) for (const auto vertex : sources.resources->kernel().vertices()) {
        const auto record = sources.resources->record(vertex);
        result.resources.push_back({std::string(sources.resources->kernel().name(vertex)), "Resource",
            "v" + std::to_string(record.version) + " / " + std::to_string(record.size) + " bytes"});
    }
    if (sources.shader_programs) for (const auto& program : *sources.shader_programs)
        for (const auto& module : program.modules)
            result.shader_graph.push_back({module, stage_name(program.stage), "Compiled"});
    if (sources.root_signature) for (const auto& binding : sources.root_signature->bindings)
        result.root_signature.push_back({binding.name,
            "Set " + std::to_string(binding.set) + " / Binding " + std::to_string(binding.binding),
            binding.type});
    if (!result.assets.empty()) {
        result.inspector.push_back({"name", "string", result.assets.front().name});
        result.inspector.push_back({"type", "AssetKind", result.assets.front().type});
        result.inspector.push_back({"source", "path", result.assets.front().detail});
    }
    result.diagnostics.push_back("Live graph snapshot");
    if (sources.compiled)
        result.diagnostics.push_back("Render Graph: " + std::to_string(sources.compiled->schedule.size()) +
                                     " passes / " + std::to_string(sources.compiled->barriers.size()) + " barriers");
    if (sources.diagnostics)
        result.diagnostics.insert(result.diagnostics.end(), sources.diagnostics->begin(),
                                  sources.diagnostics->end());
    return result;
}

} // namespace graph_engine::editor
