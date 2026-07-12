#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace graph_engine::editor {

struct NamedRow {
    std::string name;
    std::string type;
    std::string detail;
};

struct PassRow {
    std::string name;
    std::string queue;
    float cpu_ms = 0.0F;
    float gpu_ms = 0.0F;
};

struct EditorState {
    std::vector<NamedRow> scene;
    std::vector<NamedRow> assets;
    std::vector<NamedRow> content;
    std::vector<NamedRow> executors;
    std::vector<NamedRow> resources;
    std::vector<NamedRow> shader_graph;
    std::vector<NamedRow> root_signature;
    std::vector<NamedRow> inspector;
    std::vector<PassRow> passes;
    std::vector<std::string> diagnostics;
    std::uint64_t frame = 0;
};

[[nodiscard]] EditorState make_default_editor_state();
void draw_editor(EditorState& state, bool* open = nullptr);

} // namespace graph_engine::editor
