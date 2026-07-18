#pragma once

#include "graph_engine/platform/vma_allocator.hpp"

#include <vulkan/vulkan.h>

#include <cstdint>

namespace graph_engine::platform {

struct ResourceStateScope {
    VkPipelineStageFlags2 stages = VK_PIPELINE_STAGE_2_NONE;
    VkAccessFlags2 access = VK_ACCESS_2_NONE;
    VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
};

struct QueueFamilyMap {
    std::uint32_t graphics = VK_QUEUE_FAMILY_IGNORED;
    std::uint32_t compute = VK_QUEUE_FAMILY_IGNORED;
    std::uint32_t transfer = VK_QUEUE_FAMILY_IGNORED;
    std::uint32_t present = VK_QUEUE_FAMILY_IGNORED;

    [[nodiscard]] std::uint32_t family(render::QueueCapability capability) const;
};

[[nodiscard]] ResourceStateScope resource_state_scope(render::ResourceState state);
void record_barriers(VkCommandBuffer command_buffer, render::PassId before_pass,
                     const render::RenderGraph& graph,
                     const render::CompiledRenderGraph& compiled,
                     const VmaResourceArena& resources, const QueueFamilyMap& queue_families);
void record_barriers_after(VkCommandBuffer command_buffer, render::PassId source_pass,
                           const render::RenderGraph& graph,
                           const render::CompiledRenderGraph& compiled,
                           const VmaResourceArena& resources,
                           const QueueFamilyMap& queue_families);

} // namespace graph_engine::platform
