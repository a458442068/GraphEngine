#pragma once

#include "graph_engine/platform/vulkan_pipeline_layout.hpp"
#include "graph_engine/platform/vulkan_upload.hpp"

#include <vulkan/vulkan.h>

#include <cstdint>
#include <span>

namespace graph_engine::platform {

class VulkanComputePipeline {
public:
    VulkanComputePipeline(const VulkanContext& context, VkPipelineLayout layout,
                          std::span<const std::uint32_t> spirv,
                          const char* entry_point = "main");
    ~VulkanComputePipeline();
    VulkanComputePipeline(const VulkanComputePipeline&) = delete;
    VulkanComputePipeline& operator=(const VulkanComputePipeline&) = delete;
    [[nodiscard]] VkPipeline get() const noexcept { return pipeline_; }

private:
    VkDevice device_ = VK_NULL_HANDLE;
    VkPipeline pipeline_ = VK_NULL_HANDLE;
};

class VulkanGraphicsPipeline {
public:
    VulkanGraphicsPipeline(const VulkanContext& context, VkPipelineLayout layout,
                           std::span<const std::uint32_t> vertex_spirv,
                           const char* vertex_entry,
                           std::span<const std::uint32_t> fragment_spirv,
                           const char* fragment_entry, VkFormat color_format,
                           VkFormat depth_format = VK_FORMAT_UNDEFINED);
    ~VulkanGraphicsPipeline();
    VulkanGraphicsPipeline(const VulkanGraphicsPipeline&) = delete;
    VulkanGraphicsPipeline& operator=(const VulkanGraphicsPipeline&) = delete;
    [[nodiscard]] VkPipeline get() const noexcept { return pipeline_; }

private:
    VkDevice device_ = VK_NULL_HANDLE;
    VkPipeline pipeline_ = VK_NULL_HANDLE;
};

class VulkanDepthPipeline {
public:
    VulkanDepthPipeline(const VulkanContext& context, VkPipelineLayout layout,
                        std::span<const std::uint32_t> vertex_spirv,
                        const char* vertex_entry = "main",
                        VkFormat depth_format = VK_FORMAT_D32_SFLOAT);
    ~VulkanDepthPipeline();
    VulkanDepthPipeline(const VulkanDepthPipeline&) = delete;
    VulkanDepthPipeline& operator=(const VulkanDepthPipeline&) = delete;
    [[nodiscard]] VkPipeline get() const noexcept { return pipeline_; }

private:
    VkDevice device_ = VK_NULL_HANDLE;
    VkPipeline pipeline_ = VK_NULL_HANDLE;
};

class VulkanCommandList {
public:
    explicit VulkanCommandList(const VulkanContext& context);
    ~VulkanCommandList();
    VulkanCommandList(const VulkanCommandList&) = delete;
    VulkanCommandList& operator=(const VulkanCommandList&) = delete;
    void finish();
    [[nodiscard]] VkCommandBuffer get() const noexcept { return command_; }

private:
    VkDevice device_ = VK_NULL_HANDLE;
    VkCommandPool pool_ = VK_NULL_HANDLE;
    VkCommandBuffer command_ = VK_NULL_HANDLE;
    bool finished_ = false;
};

void record_compute(VkCommandBuffer command, VkPipeline pipeline,
                    VkPipelineLayout layout, std::span<const VkDescriptorSet> sets,
                    std::uint32_t x, std::uint32_t y = 1, std::uint32_t z = 1);

void record_indexed_rendering(VkCommandBuffer command, VkPipeline pipeline,
                              VkPipelineLayout layout,
                              std::span<const VkDescriptorSet> sets,
                              const UploadedPrimitive& primitive,
                              VkImageView color, VkExtent2D extent,
                              VkImageView depth = VK_NULL_HANDLE);

void record_indexed_depth_rendering(VkCommandBuffer command, VkPipeline pipeline,
                                    VkPipelineLayout layout,
                                    std::span<const VkDescriptorSet> sets,
                                    const UploadedPrimitive& primitive,
                                    VkImageView depth, VkExtent2D extent);

} // namespace graph_engine::platform
