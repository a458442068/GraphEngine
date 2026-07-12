#include "graph_engine/platform/vulkan_pipeline_layout.hpp"

#include <algorithm>
#include <stdexcept>

namespace graph_engine::platform {

VkDescriptorType descriptor_type(shader::DescriptorKind kind) {
    switch (kind) {
    case shader::DescriptorKind::constant_buffer: return VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    case shader::DescriptorKind::sampled_image: return VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    case shader::DescriptorKind::storage_image: return VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    case shader::DescriptorKind::sampler: return VK_DESCRIPTOR_TYPE_SAMPLER;
    case shader::DescriptorKind::storage_buffer: return VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    }
    throw std::logic_error("unknown descriptor kind");
}

VkShaderStageFlags shader_stages(shader::ShaderVisibility visibility) {
    VkShaderStageFlags result = 0;
    const auto flags = static_cast<std::uint8_t>(visibility);
    if ((flags & static_cast<std::uint8_t>(shader::ShaderVisibility::vertex)) != 0)
        result |= VK_SHADER_STAGE_VERTEX_BIT;
    if ((flags & static_cast<std::uint8_t>(shader::ShaderVisibility::fragment)) != 0)
        result |= VK_SHADER_STAGE_FRAGMENT_BIT;
    if ((flags & static_cast<std::uint8_t>(shader::ShaderVisibility::compute)) != 0)
        result |= VK_SHADER_STAGE_COMPUTE_BIT;
    if (result == 0) throw std::invalid_argument("descriptor has no shader visibility");
    return result;
}

std::vector<DescriptorSetPlan> plan_descriptor_sets(const shader::RootSignature& signature) {
    std::uint32_t set_count = 0;
    for (const auto& binding : signature.bindings) set_count = std::max(set_count, binding.set + 1);
    std::vector<DescriptorSetPlan> result(set_count);
    for (std::uint32_t set = 0; set < set_count; ++set) result[set].set = set;
    for (const auto& binding : signature.bindings) {
        result[binding.set].bindings.push_back({binding.binding, descriptor_type(binding.descriptor),
                                                shader_stages(binding.visibility), 1});
    }
    for (auto& set : result)
        std::ranges::sort(set.bindings, {}, &DescriptorBindingPlan::binding);
    return result;
}

VulkanPipelineLayout::VulkanPipelineLayout(const VulkanContext& context,
                                           const shader::RootSignature& signature)
    : device_(context.device()) {
    try {
        for (const auto& set : plan_descriptor_sets(signature)) {
            std::vector<VkDescriptorSetLayoutBinding> bindings;
            bindings.reserve(set.bindings.size());
            for (const auto& binding : set.bindings)
                bindings.push_back({binding.binding, binding.type, binding.count, binding.stages, nullptr});
            const VkDescriptorSetLayoutCreateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
                nullptr, 0, static_cast<std::uint32_t>(bindings.size()), bindings.data()};
            VkDescriptorSetLayout layout = VK_NULL_HANDLE;
            if (vkCreateDescriptorSetLayout(device_, &info, nullptr, &layout) != VK_SUCCESS)
                throw std::runtime_error("create Vulkan descriptor set layout");
            set_layouts_.push_back(layout);
        }
        const VkPipelineLayoutCreateInfo info{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, nullptr, 0,
            static_cast<std::uint32_t>(set_layouts_.size()), set_layouts_.data(), 0, nullptr};
        if (vkCreatePipelineLayout(device_, &info, nullptr, &layout_) != VK_SUCCESS)
            throw std::runtime_error("create Vulkan pipeline layout");
    } catch (...) {
        for (const auto layout : set_layouts_) vkDestroyDescriptorSetLayout(device_, layout, nullptr);
        set_layouts_.clear();
        throw;
    }
}

VulkanPipelineLayout::~VulkanPipelineLayout() {
    if (layout_) vkDestroyPipelineLayout(device_, layout_, nullptr);
    for (const auto layout : set_layouts_) vkDestroyDescriptorSetLayout(device_, layout, nullptr);
}

} // namespace graph_engine::platform
