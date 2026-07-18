#include "graph_engine/platform/vulkan_barriers.hpp"

#include <stdexcept>
#include <vector>

namespace graph_engine::platform {

std::uint32_t QueueFamilyMap::family(render::QueueCapability capability) const {
    switch (capability) {
    case render::QueueCapability::graphics: return graphics;
    case render::QueueCapability::compute: return compute;
    case render::QueueCapability::transfer: return transfer;
    case render::QueueCapability::present: return present;
    case render::QueueCapability::none: return VK_QUEUE_FAMILY_IGNORED;
    }
    throw std::logic_error("unknown queue capability");
}

ResourceStateScope resource_state_scope(render::ResourceState state) {
    switch (state) {
    case render::ResourceState::undefined:
        return {};
    case render::ResourceState::shader_read:
        return {VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT |
                    VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                VK_ACCESS_2_SHADER_READ_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    case render::ResourceState::color_attachment:
        return {VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    case render::ResourceState::depth_attachment:
        return {VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
                    VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL};
    case render::ResourceState::transfer_source:
        return {VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT,
                VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL};
    case render::ResourceState::transfer_destination:
        return {VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL};
    case render::ResourceState::present:
        return {VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR};
    }
    throw std::logic_error("unknown resource state");
}

namespace {

void record_barrier_phase(VkCommandBuffer command_buffer, render::PassId pass,
                          bool release, const render::RenderGraph& graph,
                          const render::CompiledRenderGraph& compiled,
                          const VmaResourceArena& resources,
                          const QueueFamilyMap& queue_families) {
    std::vector<VkBufferMemoryBarrier2> buffers;
    std::vector<VkImageMemoryBarrier2> images;
    for (const auto& barrier : compiled.barriers) {
        if (!release && barrier.before_pass != pass) continue;
        const auto source = resource_state_scope(barrier.before);
        const auto target = resource_state_scope(barrier.after);
        const auto& description = graph.get_resource(barrier.resource);
        const auto& realized = resources.resource(barrier.resource);
        auto source_family = barrier.release_acquire
            ? queue_families.family(barrier.source_queue) : VK_QUEUE_FAMILY_IGNORED;
        auto target_family = barrier.release_acquire
            ? queue_families.family(barrier.target_queue) : VK_QUEUE_FAMILY_IGNORED;
        const bool ownership_transfer = barrier.release_acquire &&
                                        source_family != target_family;
        if (release && (!ownership_transfer || barrier.source_pass != pass)) continue;
        if (!ownership_transfer) {
            source_family = VK_QUEUE_FAMILY_IGNORED;
            target_family = VK_QUEUE_FAMILY_IGNORED;
        }
        const auto source_stages = ownership_transfer && !release
            ? VkPipelineStageFlags2{VK_PIPELINE_STAGE_2_NONE} : source.stages;
        const auto source_access = ownership_transfer && !release
            ? VkAccessFlags2{VK_ACCESS_2_NONE} : source.access;
        const auto target_stages = ownership_transfer && release
            ? VkPipelineStageFlags2{VK_PIPELINE_STAGE_2_NONE} : target.stages;
        const auto target_access = ownership_transfer && release
            ? VkAccessFlags2{VK_ACCESS_2_NONE} : target.access;
        if (description.kind == render::ResourceKind::buffer) {
            if (!realized.buffer) throw std::runtime_error("render graph buffer is not bound");
            buffers.push_back({VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2, nullptr,
                source_stages, source_access, target_stages, target_access,
                source_family, target_family, realized.buffer, 0, VK_WHOLE_SIZE});
        } else {
            if (!realized.image) throw std::runtime_error("render graph image is not bound");
            const auto aspect = description.format == render::PixelFormat::d32_sfloat
                ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
            images.push_back({VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2, nullptr,
                source_stages, source_access, target_stages, target_access,
                source.layout, target.layout, source_family, target_family, realized.image,
                {aspect, 0, description.mip_levels, 0, description.array_layers}});
        }
    }
    if (buffers.empty() && images.empty()) return;
    const VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO, nullptr, 0,
        0, nullptr, static_cast<std::uint32_t>(buffers.size()), buffers.data(),
        static_cast<std::uint32_t>(images.size()), images.data()};
    vkCmdPipelineBarrier2(command_buffer, &dependency);
}

} // namespace

void record_barriers(VkCommandBuffer command_buffer, render::PassId before_pass,
                     const render::RenderGraph& graph,
                     const render::CompiledRenderGraph& compiled,
                     const VmaResourceArena& resources, const QueueFamilyMap& queue_families) {
    record_barrier_phase(command_buffer, before_pass, false, graph, compiled, resources,
                         queue_families);
}

void record_barriers_after(VkCommandBuffer command_buffer, render::PassId source_pass,
                           const render::RenderGraph& graph,
                           const render::CompiledRenderGraph& compiled,
                           const VmaResourceArena& resources,
                           const QueueFamilyMap& queue_families) {
    record_barrier_phase(command_buffer, source_pass, true, graph, compiled, resources,
                         queue_families);
}

} // namespace graph_engine::platform
