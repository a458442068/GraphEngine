#include "graph_engine/platform/vulkan_pipeline.hpp"

#include <array>
#include <cstddef>
#include <stdexcept>

namespace graph_engine::platform {
namespace {

void check(VkResult result, const char* operation) {
    if (result != VK_SUCCESS) throw std::runtime_error(operation);
}

VkShaderModule shader_module(VkDevice device, std::span<const std::uint32_t> spirv) {
    if (spirv.empty()) throw std::invalid_argument("SPIR-V cannot be empty");
    const VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, nullptr, 0,
        spirv.size_bytes(), spirv.data()};
    VkShaderModule result = VK_NULL_HANDLE;
    check(vkCreateShaderModule(device, &info, nullptr, &result), "create Vulkan shader module");
    return result;
}

} // namespace

VulkanComputePipeline::VulkanComputePipeline(const VulkanContext& context, VkPipelineLayout layout,
                                             std::span<const std::uint32_t> spirv,
                                             const char* entry_point)
    : device_(context.device()) {
    const auto shader = shader_module(device_, spirv);
    const VkPipelineShaderStageCreateInfo stage{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
        nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, shader, entry_point, nullptr};
    const VkComputePipelineCreateInfo info{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO, nullptr,
        0, stage, layout, VK_NULL_HANDLE, -1};
    const auto result = vkCreateComputePipelines(device_, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline_);
    vkDestroyShaderModule(device_, shader, nullptr);
    check(result, "create Vulkan compute pipeline");
}

VulkanComputePipeline::~VulkanComputePipeline() {
    if (pipeline_) vkDestroyPipeline(device_, pipeline_, nullptr);
}

VulkanGraphicsPipeline::VulkanGraphicsPipeline(const VulkanContext& context, VkPipelineLayout layout,
                                               std::span<const std::uint32_t> vertex_spirv,
                                               const char* vertex_entry,
                                               std::span<const std::uint32_t> fragment_spirv,
                                               const char* fragment_entry, VkFormat color_format,
                                               VkFormat depth_format)
    : device_(context.device()) {
    const auto vertex = shader_module(device_, vertex_spirv);
    VkShaderModule fragment = VK_NULL_HANDLE;
    try {
        fragment = shader_module(device_, fragment_spirv);
        const std::array stages{
            VkPipelineShaderStageCreateInfo{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vertex, vertex_entry, nullptr},
            VkPipelineShaderStageCreateInfo{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, fragment, fragment_entry, nullptr}};
        const VkVertexInputBindingDescription binding{0, sizeof(asset::GltfVertex),
                                                       VK_VERTEX_INPUT_RATE_VERTEX};
        const std::array attributes{
            VkVertexInputAttributeDescription{0, 0, VK_FORMAT_R32G32B32_SFLOAT,
                offsetof(asset::GltfVertex, position)},
            VkVertexInputAttributeDescription{1, 0, VK_FORMAT_R32G32B32_SFLOAT,
                offsetof(asset::GltfVertex, normal)},
            VkVertexInputAttributeDescription{2, 0, VK_FORMAT_R32G32_SFLOAT,
                offsetof(asset::GltfVertex, texcoord)}};
        const VkPipelineVertexInputStateCreateInfo vertex_input{
            VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO, nullptr, 0, 1, &binding,
            static_cast<std::uint32_t>(attributes.size()), attributes.data()};
        const VkPipelineInputAssemblyStateCreateInfo assembly{
            VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, nullptr, 0,
            VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, VK_FALSE};
        const VkPipelineViewportStateCreateInfo viewport{
            VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, nullptr, 0, 1, nullptr, 1, nullptr};
        const VkPipelineRasterizationStateCreateInfo raster{
            VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, nullptr, 0, VK_FALSE,
            VK_FALSE, VK_POLYGON_MODE_FILL, VK_CULL_MODE_BACK_BIT, VK_FRONT_FACE_COUNTER_CLOCKWISE,
            VK_FALSE, 0.0F, 0.0F, 0.0F, 1.0F};
        const VkPipelineMultisampleStateCreateInfo multisample{
            VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, nullptr, 0,
            VK_SAMPLE_COUNT_1_BIT, VK_FALSE, 1.0F, nullptr, VK_FALSE, VK_FALSE};
        const bool has_depth = depth_format != VK_FORMAT_UNDEFINED;
        const VkPipelineDepthStencilStateCreateInfo depth{
            VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO, nullptr, 0,
            has_depth ? VK_TRUE : VK_FALSE, has_depth ? VK_TRUE : VK_FALSE,
            VK_COMPARE_OP_LESS_OR_EQUAL, VK_FALSE, VK_FALSE, {}, {}, 0.0F, 1.0F};
        const VkPipelineColorBlendAttachmentState attachment{VK_FALSE,
            VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ZERO, VK_BLEND_OP_ADD,
            VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ZERO, VK_BLEND_OP_ADD,
            VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT};
        const VkPipelineColorBlendStateCreateInfo blend{
            VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, nullptr, 0, VK_FALSE,
            VK_LOGIC_OP_COPY, 1, &attachment, {0.0F, 0.0F, 0.0F, 0.0F}};
        constexpr std::array dynamic_states{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        const VkPipelineDynamicStateCreateInfo dynamic{
            VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, nullptr, 0,
            static_cast<std::uint32_t>(dynamic_states.size()), dynamic_states.data()};
        const VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
            nullptr, 0, 1, &color_format, depth_format, VK_FORMAT_UNDEFINED};
        const VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
            &rendering, 0, static_cast<std::uint32_t>(stages.size()), stages.data(), &vertex_input,
            &assembly, nullptr, &viewport, &raster, &multisample, &depth, &blend, &dynamic,
            layout, VK_NULL_HANDLE, 0, VK_NULL_HANDLE, -1};
        check(vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline_),
              "create Vulkan graphics pipeline");
    } catch (...) {
        if (fragment) vkDestroyShaderModule(device_, fragment, nullptr);
        vkDestroyShaderModule(device_, vertex, nullptr);
        throw;
    }
    vkDestroyShaderModule(device_, fragment, nullptr);
    vkDestroyShaderModule(device_, vertex, nullptr);
}

VulkanGraphicsPipeline::~VulkanGraphicsPipeline() {
    if (pipeline_) vkDestroyPipeline(device_, pipeline_, nullptr);
}

VulkanDepthPipeline::VulkanDepthPipeline(const VulkanContext& context, VkPipelineLayout layout,
                                         std::span<const std::uint32_t> vertex_spirv,
                                         const char* vertex_entry, VkFormat depth_format)
    : device_(context.device()) {
    if (depth_format == VK_FORMAT_UNDEFINED)
        throw std::invalid_argument("depth pipeline requires a depth format");
    const auto vertex = shader_module(device_, vertex_spirv);
    const VkPipelineShaderStageCreateInfo stage{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
        nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vertex, vertex_entry, nullptr};
    const VkVertexInputBindingDescription binding{0, sizeof(asset::GltfVertex),
                                                   VK_VERTEX_INPUT_RATE_VERTEX};
    const std::array attributes{
        VkVertexInputAttributeDescription{0, 0, VK_FORMAT_R32G32B32_SFLOAT,
            offsetof(asset::GltfVertex, position)},
        VkVertexInputAttributeDescription{1, 0, VK_FORMAT_R32G32B32_SFLOAT,
            offsetof(asset::GltfVertex, normal)},
        VkVertexInputAttributeDescription{2, 0, VK_FORMAT_R32G32_SFLOAT,
            offsetof(asset::GltfVertex, texcoord)}};
    const VkPipelineVertexInputStateCreateInfo vertex_input{
        VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO, nullptr, 0, 1, &binding,
        static_cast<std::uint32_t>(attributes.size()), attributes.data()};
    const VkPipelineInputAssemblyStateCreateInfo assembly{
        VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, nullptr, 0,
        VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, VK_FALSE};
    const VkPipelineViewportStateCreateInfo viewport{
        VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, nullptr, 0, 1, nullptr, 1, nullptr};
    const VkPipelineRasterizationStateCreateInfo raster{
        VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, nullptr, 0, VK_FALSE,
        VK_FALSE, VK_POLYGON_MODE_FILL, VK_CULL_MODE_BACK_BIT, VK_FRONT_FACE_COUNTER_CLOCKWISE,
        VK_FALSE, 0.0F, 0.0F, 0.0F, 1.0F};
    const VkPipelineMultisampleStateCreateInfo multisample{
        VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, nullptr, 0,
        VK_SAMPLE_COUNT_1_BIT, VK_FALSE, 1.0F, nullptr, VK_FALSE, VK_FALSE};
    const VkPipelineDepthStencilStateCreateInfo depth{
        VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO, nullptr, 0,
        VK_TRUE, VK_TRUE, VK_COMPARE_OP_LESS_OR_EQUAL, VK_FALSE, VK_FALSE, {}, {}, 0.0F, 1.0F};
    const VkPipelineColorBlendStateCreateInfo blend{
        VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, nullptr, 0, VK_FALSE,
        VK_LOGIC_OP_COPY, 0, nullptr, {0.0F, 0.0F, 0.0F, 0.0F}};
    constexpr std::array dynamic_states{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    const VkPipelineDynamicStateCreateInfo dynamic{
        VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, nullptr, 0,
        static_cast<std::uint32_t>(dynamic_states.size()), dynamic_states.data()};
    const VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
        nullptr, 0, 0, nullptr, depth_format, VK_FORMAT_UNDEFINED};
    const VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
        &rendering, 0, 1, &stage, &vertex_input, &assembly, nullptr, &viewport, &raster,
        &multisample, &depth, &blend, &dynamic, layout, VK_NULL_HANDLE, 0, VK_NULL_HANDLE, -1};
    const auto result = vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &info, nullptr,
                                                   &pipeline_);
    vkDestroyShaderModule(device_, vertex, nullptr);
    check(result, "create Vulkan depth pipeline");
}

VulkanDepthPipeline::~VulkanDepthPipeline() {
    if (pipeline_) vkDestroyPipeline(device_, pipeline_, nullptr);
}

VulkanCommandList::VulkanCommandList(const VulkanContext& context) : device_(context.device()) {
    const VkCommandPoolCreateInfo pool_info{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr,
        VK_COMMAND_POOL_CREATE_TRANSIENT_BIT, context.graphics_queue_family()};
    check(vkCreateCommandPool(device_, &pool_info, nullptr, &pool_), "create Vulkan command pool");
    try {
        const VkCommandBufferAllocateInfo allocate{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
            nullptr, pool_, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
        check(vkAllocateCommandBuffers(device_, &allocate, &command_), "allocate Vulkan command buffer");
        const VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr,
            VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr};
        check(vkBeginCommandBuffer(command_, &begin), "begin Vulkan command buffer");
    } catch (...) {
        vkDestroyCommandPool(device_, pool_, nullptr);
        pool_ = VK_NULL_HANDLE;
        throw;
    }
}

VulkanCommandList::~VulkanCommandList() {
    if (pool_) vkDestroyCommandPool(device_, pool_, nullptr);
}

void VulkanCommandList::finish() {
    if (finished_) throw std::logic_error("Vulkan command list already finished");
    check(vkEndCommandBuffer(command_), "end Vulkan command buffer");
    finished_ = true;
}

void record_compute(VkCommandBuffer command, VkPipeline pipeline, VkPipelineLayout layout,
                    std::span<const VkDescriptorSet> sets, std::uint32_t x,
                    std::uint32_t y, std::uint32_t z) {
    if (!command || !pipeline || x == 0 || y == 0 || z == 0)
        throw std::invalid_argument("invalid compute dispatch");
    vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
    if (!sets.empty()) vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_COMPUTE, layout,
        0, static_cast<std::uint32_t>(sets.size()), sets.data(), 0, nullptr);
    vkCmdDispatch(command, x, y, z);
}

void record_indexed_rendering(VkCommandBuffer command, VkPipeline pipeline,
                              VkPipelineLayout layout, std::span<const VkDescriptorSet> sets,
                              const UploadedPrimitive& primitive, VkImageView color,
                              VkExtent2D extent, VkImageView depth) {
    if (!command || !pipeline || !primitive.vertices.buffer || !primitive.indices.buffer ||
        !color || extent.width == 0 || extent.height == 0)
        throw std::invalid_argument("invalid indexed rendering arguments");
    const VkRenderingAttachmentInfo color_attachment{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
        nullptr, color, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_RESOLVE_MODE_NONE,
        VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED, VK_ATTACHMENT_LOAD_OP_CLEAR,
        VK_ATTACHMENT_STORE_OP_STORE, {.color = {{0.02F, 0.03F, 0.04F, 1.0F}}}};
    VkRenderingAttachmentInfo depth_attachment{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
        nullptr, depth, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_RESOLVE_MODE_NONE,
        VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED, VK_ATTACHMENT_LOAD_OP_CLEAR,
        VK_ATTACHMENT_STORE_OP_STORE, {.depthStencil = {1.0F, 0}}};
    const VkRect2D area{{0, 0}, extent};
    const VkRenderingInfo rendering{VK_STRUCTURE_TYPE_RENDERING_INFO, nullptr, 0, area, 1, 0,
        1, &color_attachment, depth ? &depth_attachment : nullptr, nullptr};
    vkCmdBeginRendering(command, &rendering);
    const VkViewport viewport{0.0F, 0.0F, static_cast<float>(extent.width),
        static_cast<float>(extent.height), 0.0F, 1.0F};
    vkCmdSetViewport(command, 0, 1, &viewport);
    vkCmdSetScissor(command, 0, 1, &area);
    vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    if (!sets.empty()) vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_GRAPHICS, layout,
        0, static_cast<std::uint32_t>(sets.size()), sets.data(), 0, nullptr);
    constexpr VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(command, 0, 1, &primitive.vertices.buffer, &offset);
    vkCmdBindIndexBuffer(command, primitive.indices.buffer, 0, VK_INDEX_TYPE_UINT32);
    vkCmdDrawIndexed(command, static_cast<std::uint32_t>(primitive.indices.size / sizeof(std::uint32_t)),
                     1, 0, 0, 0);
    vkCmdEndRendering(command);
}

void record_indexed_depth_rendering(VkCommandBuffer command, VkPipeline pipeline,
                                    VkPipelineLayout layout,
                                    std::span<const VkDescriptorSet> sets,
                                    const UploadedPrimitive& primitive,
                                    VkImageView depth, VkExtent2D extent) {
    if (!command || !pipeline || !primitive.vertices.buffer || !primitive.indices.buffer ||
        !depth || extent.width == 0 || extent.height == 0)
        throw std::invalid_argument("invalid indexed depth rendering arguments");
    const VkRenderingAttachmentInfo depth_attachment{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
        nullptr, depth, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_RESOLVE_MODE_NONE,
        VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED, VK_ATTACHMENT_LOAD_OP_CLEAR,
        VK_ATTACHMENT_STORE_OP_STORE, {.depthStencil = {1.0F, 0}}};
    const VkRect2D area{{0, 0}, extent};
    const VkRenderingInfo rendering{VK_STRUCTURE_TYPE_RENDERING_INFO, nullptr, 0, area, 1, 0,
        0, nullptr, &depth_attachment, nullptr};
    vkCmdBeginRendering(command, &rendering);
    const VkViewport viewport{0.0F, 0.0F, static_cast<float>(extent.width),
        static_cast<float>(extent.height), 0.0F, 1.0F};
    vkCmdSetViewport(command, 0, 1, &viewport);
    vkCmdSetScissor(command, 0, 1, &area);
    vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    if (!sets.empty()) vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_GRAPHICS, layout,
        0, static_cast<std::uint32_t>(sets.size()), sets.data(), 0, nullptr);
    constexpr VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(command, 0, 1, &primitive.vertices.buffer, &offset);
    vkCmdBindIndexBuffer(command, primitive.indices.buffer, 0, VK_INDEX_TYPE_UINT32);
    vkCmdDrawIndexed(command, static_cast<std::uint32_t>(primitive.indices.size / sizeof(std::uint32_t)),
                     1, 0, 0, 0);
    vkCmdEndRendering(command);
}

} // namespace graph_engine::platform
