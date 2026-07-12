#pragma once

#include "graph_engine/platform/vulkan_context.hpp"
#include "graph_engine/shader/root_signature.hpp"

#include <vulkan/vulkan.h>

#include <cstdint>
#include <vector>

namespace graph_engine::platform {

struct DescriptorBindingPlan {
    std::uint32_t binding = 0;
    VkDescriptorType type = VK_DESCRIPTOR_TYPE_MAX_ENUM;
    VkShaderStageFlags stages = 0;
    std::uint32_t count = 1;
};

struct DescriptorSetPlan {
    std::uint32_t set = 0;
    std::vector<DescriptorBindingPlan> bindings;
};

[[nodiscard]] VkDescriptorType descriptor_type(shader::DescriptorKind kind);
[[nodiscard]] VkShaderStageFlags shader_stages(shader::ShaderVisibility visibility);
[[nodiscard]] std::vector<DescriptorSetPlan> plan_descriptor_sets(
    const shader::RootSignature& signature);

class VulkanPipelineLayout {
public:
    VulkanPipelineLayout(const VulkanContext& context, const shader::RootSignature& signature);
    ~VulkanPipelineLayout();
    VulkanPipelineLayout(const VulkanPipelineLayout&) = delete;
    VulkanPipelineLayout& operator=(const VulkanPipelineLayout&) = delete;

    [[nodiscard]] VkPipelineLayout get() const noexcept { return layout_; }
    [[nodiscard]] const std::vector<VkDescriptorSetLayout>& set_layouts() const noexcept {
        return set_layouts_;
    }

private:
    VkDevice device_ = VK_NULL_HANDLE;
    std::vector<VkDescriptorSetLayout> set_layouts_;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
};

} // namespace graph_engine::platform
