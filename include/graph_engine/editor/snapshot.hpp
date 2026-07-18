#pragma once

#include "graph_engine/asset/asset_graph.hpp"
#include "graph_engine/editor/panels.hpp"
#include "graph_engine/render/render_graph.hpp"
#include "graph_engine/shader/root_signature.hpp"

namespace graph_engine::editor {

struct EditorSources {
    const GraphKernel* scene = nullptr;
    const asset::AssetGraph* assets = nullptr;
    const asset::ContentGraph* content = nullptr;
    const render::ExecutorGraph* executors = nullptr;
    const render::RenderGraph* render_graph = nullptr;
    const render::CompiledRenderGraph* compiled = nullptr;
    const render::ResourceGraph* resources = nullptr;
    const std::vector<shader::Program>* shader_programs = nullptr;
    const shader::RootSignature* root_signature = nullptr;
    const std::vector<std::string>* diagnostics = nullptr;
};

[[nodiscard]] EditorState snapshot_editor(const EditorSources& sources);

} // namespace graph_engine::editor
