#include "graph_engine/editor/panels.hpp"

namespace ImGui {

void GraphEngineShowDemoWindow(bool* open) {
    static auto state = graph_engine::editor::make_default_editor_state();
    graph_engine::editor::draw_editor(state, open);
}

} // namespace ImGui

#define ShowDemoWindow GraphEngineShowDemoWindow
#include "../../third_party/imgui/examples/example_sdl3_vulkan/main.cpp"
