#pragma once

#include "graph_engine/platform/vulkan_pipeline_layout.hpp"

#include <vulkan/vulkan.h>

#include <cstdint>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace graph_engine::platform {

class VulkanSampler {
public:
    explicit VulkanSampler(const VulkanContext& context);
    ~VulkanSampler();
    VulkanSampler(const VulkanSampler&) = delete;
    VulkanSampler& operator=(const VulkanSampler&) = delete;
    [[nodiscard]] VkSampler get() const noexcept { return sampler_; }

private:
    VkDevice device_ = VK_NULL_HANDLE;
    VkSampler sampler_ = VK_NULL_HANDLE;
};

class VulkanDescriptorArena {
public:
    VulkanDescriptorArena(const VulkanContext& context,
                          const shader::RootSignature& signature,
                          const VulkanPipelineLayout& pipeline_layout);
    ~VulkanDescriptorArena();
    VulkanDescriptorArena(const VulkanDescriptorArena&) = delete;
    VulkanDescriptorArena& operator=(const VulkanDescriptorArena&) = delete;

    void write_buffer(std::string_view name, VkBuffer buffer, VkDeviceSize size,
                      VkDeviceSize offset = 0);
    void write_image(std::string_view name, VkImageView image,
                     VkImageLayout layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    void write_sampler(std::string_view name, VkSampler sampler);

    [[nodiscard]] VkDescriptorSet set(std::uint32_t index) const;
    [[nodiscard]] const std::vector<VkDescriptorSet>& sets() const noexcept { return sets_; }
    [[nodiscard]] bool written(std::string_view name) const;

private:
    [[nodiscard]] const shader::Binding& binding(std::string_view name) const;
    void mark_written(std::string_view name);

    VkDevice device_ = VK_NULL_HANDLE;
    VkDescriptorPool pool_ = VK_NULL_HANDLE;
    std::vector<VkDescriptorSet> sets_;
    std::vector<shader::Binding> bindings_;
    std::unordered_map<std::string, std::size_t> by_name_;
    std::unordered_map<std::string, bool> written_;
};

} // namespace graph_engine::platform
