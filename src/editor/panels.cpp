#include "graph_engine/editor/panels.hpp"

#include <imgui.h>

#include <array>

namespace graph_engine::editor {
namespace {

void draw_rows(const char* title, const std::vector<NamedRow>& rows) {
    ImGui::Begin(title);
    if (ImGui::BeginTable(title, 3, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                                      ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY)) {
        ImGui::TableSetupColumn("Name");
        ImGui::TableSetupColumn("Type");
        ImGui::TableSetupColumn("State");
        ImGui::TableHeadersRow();
        for (const auto& row : rows) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0); ImGui::TextUnformatted(row.name.c_str());
            ImGui::TableSetColumnIndex(1); ImGui::TextUnformatted(row.type.c_str());
            ImGui::TableSetColumnIndex(2); ImGui::TextUnformatted(row.detail.c_str());
        }
        ImGui::EndTable();
    }
    ImGui::End();
}

} // namespace

EditorState make_default_editor_state() {
    return {
        .scene = {{"Camera", "Entity", "Active"}, {"Sun", "DirectionalLight", "Active"},
                  {"Sponza", "Prefab", "Loaded"}},
        .assets = {{"scene.gltf", "Scene", "Cooked"}, {"pbr.slang", "Shader", "Compiled"},
                   {"stone_basecolor.png", "Texture", "Resident"}},
        .content = {{"ScenePackage", "CPU", "12.4 MiB"}, {"Geometry", "Device", "48.0 MiB"},
                    {"Textures", "Device", "96.0 MiB"}},
        .executors = {{"Adapter0", "Adapter", "Selected"}, {"Device0", "Device", "Vulkan 1.4"},
                      {"Graphics", "Queue", "Family 0"}},
        .resources = {{"ShadowMap", "D32", "DepthAttachment"}, {"HdrColor", "RGBA16F", "ShaderRead"},
                      {"BackBuffer", "Swapchain", "Present"}},
        .shader_graph = {{"WorldNormal", "Fragment", "Connected"}, {"Lighting", "Fragment", "Connected"},
                         {"ToneMapping", "Compute", "Compiled"}},
        .root_signature = {{"Camera", "Set 1 / Binding 0", "ConstantBuffer"},
                           {"Albedo", "Set 2 / Binding 0", "Texture2D"},
                           {"LinearSampler", "Set 2 / Binding 1", "Sampler"}},
        .inspector = {{"name", "string", "Sponza"}, {"visible", "bool", "true"},
                      {"transform", "float4x4", "Identity"}},
        .passes = {{"Shadow", "Graphics", 0.12F, 0.45F}, {"DepthPrepass", "Graphics", 0.08F, 0.31F},
                   {"ForwardPbr", "Graphics", 0.21F, 1.84F}, {"Sky", "Graphics", 0.03F, 0.09F},
                   {"ToneMapping", "Compute", 0.04F, 0.16F}, {"ImGui", "Graphics", 0.09F, 0.12F},
                   {"Present", "Present", 0.01F, 0.0F}},
        .diagnostics = {"Render Graph compiled", "Slang reflection matches RSG"},
        .frame = 0
    };
}

void draw_editor(EditorState& state, bool* open) {
    if (open && !*open) return;
    ++state.frame;
    if (ImGui::BeginMainMenuBar()) {
        if (ImGui::BeginMenu("File")) {
            ImGui::MenuItem("Open Scene");
            ImGui::MenuItem("Cook Content");
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Build")) {
            ImGui::MenuItem("Compile Graphs");
            ImGui::MenuItem("Reload Shaders");
            ImGui::EndMenu();
        }
        ImGui::Text("Frame %llu", static_cast<unsigned long long>(state.frame));
        ImGui::EndMainMenuBar();
    }
    draw_rows("Scene", state.scene);
    draw_rows("Asset", state.assets);
    draw_rows("Content", state.content);
    draw_rows("Executor", state.executors);
    draw_rows("Resource", state.resources);
    draw_rows("Shader Graph", state.shader_graph);
    draw_rows("Root Signature", state.root_signature);
    draw_rows("Inspector", state.inspector);

    ImGui::Begin("Render Graph");
    if (ImGui::BeginTable("Passes", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
        constexpr std::array headers{"Pass", "Queue", "CPU ms", "GPU ms"};
        for (const auto* header : headers) ImGui::TableSetupColumn(header);
        ImGui::TableHeadersRow();
        for (const auto& pass : state.passes) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0); ImGui::TextUnformatted(pass.name.c_str());
            ImGui::TableSetColumnIndex(1); ImGui::TextUnformatted(pass.queue.c_str());
            ImGui::TableSetColumnIndex(2); ImGui::Text("%.2f", pass.cpu_ms);
            ImGui::TableSetColumnIndex(3); ImGui::Text("%.2f", pass.gpu_ms);
        }
        ImGui::EndTable();
    }
    ImGui::End();

    ImGui::Begin("Diagnostics");
    for (const auto& diagnostic : state.diagnostics) ImGui::BulletText("%s", diagnostic.c_str());
    ImGui::End();
}

} // namespace graph_engine::editor
