#pragma once

#include "graph_engine/render/render_graph.hpp"

namespace graph_engine::render {

struct PbrPipeline {
    RenderGraph graph;
    VirtualResourceId shadow_map;
    VirtualResourceId depth;
    VirtualResourceId hdr_color;
    VirtualResourceId back_buffer;
    PassId shadow;
    PassId depth_prepass;
    PassId forward;
    PassId sky;
    PassId tone_mapping;
    PassId imgui;
    PassId present;
};

inline PbrPipeline make_pbr_pipeline(std::uint32_t width, std::uint32_t height) {
    PbrPipeline result;
    const auto pixels = static_cast<std::uint64_t>(width) * height;
    result.shadow_map = result.graph.resource({"ShadowMap", 2048ULL * 2048ULL * 4ULL});
    result.depth = result.graph.resource({"SceneDepth", pixels * 4ULL});
    result.hdr_color = result.graph.resource({"HdrColor", pixels * 8ULL});
    result.back_buffer = result.graph.resource(
        {"BackBuffer", pixels * 4ULL, true, true, ResourceState::present});

    result.shadow = result.graph.pass("Shadow", QueueCapability::graphics);
    result.depth_prepass = result.graph.pass("DepthPrepass", QueueCapability::graphics);
    result.forward = result.graph.pass("ForwardPbr", QueueCapability::graphics);
    result.sky = result.graph.pass("Sky", QueueCapability::graphics);
    result.tone_mapping = result.graph.pass("ToneMapping", QueueCapability::compute);
    result.imgui = result.graph.pass("ImGui", QueueCapability::graphics);
    result.present = result.graph.pass("Present", QueueCapability::present, true);

    result.graph.attachment(result.shadow, result.shadow_map, ResourceState::depth_attachment);
    result.graph.attachment(result.depth_prepass, result.depth, ResourceState::depth_attachment);
    result.graph.read(result.forward, result.shadow_map);
    result.graph.read(result.forward, result.depth);
    result.graph.attachment(result.forward, result.hdr_color, ResourceState::color_attachment);
    result.graph.read(result.sky, result.depth);
    result.graph.attachment(result.sky, result.hdr_color, ResourceState::color_attachment);
    result.graph.read(result.tone_mapping, result.hdr_color);
    result.graph.write(result.tone_mapping, result.back_buffer, ResourceState::transfer_destination);
    result.graph.attachment(result.imgui, result.back_buffer, ResourceState::color_attachment);
    result.graph.read(result.present, result.back_buffer, ResourceState::present);
    return result;
}

} // namespace graph_engine::render
