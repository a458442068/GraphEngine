#pragma once

#include "graph_engine/platform/vulkan_barriers.hpp"
#include "graph_engine/render/pbr_execution.hpp"

#include <functional>

namespace graph_engine::platform {

using PbrPassBody = std::function<void(render::PbrPassKind, VkCommandBuffer)>;

inline void record_pbr_pass(VkCommandBuffer command_buffer,
                            const render::PbrPassCommand& command,
                            const render::PbrPipeline& pipeline,
                            const render::CompiledRenderGraph& compiled,
                            const VmaResourceArena& resources,
                            const QueueFamilyMap& queue_families,
                            const PbrPassBody& body) {
    if (!command_buffer || !body) throw std::invalid_argument("invalid PBR pass recorder");
    record_barriers(command_buffer, command.pass, pipeline.graph, compiled, resources,
                    queue_families);
    body(command.kind, command_buffer);
    record_barriers_after(command_buffer, command.pass, pipeline.graph, compiled, resources,
                          queue_families);
}

} // namespace graph_engine::platform
