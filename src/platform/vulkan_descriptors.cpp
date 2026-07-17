#include "graph_engine/platform/vulkan_descriptors.hpp"

#include <map>
#include <stdexcept>
#include <string>

namespace graph_engine::platform {

VulkanSampler::VulkanSampler(const VulkanContext& context) : device_(context.device()) {
    const VkSamplerCreateInfo info{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO, nullptr, 0,
        VK_FILTER_LINEAR, VK_FILTER_LINEAR, VK_SAMPLER_MIPMAP_MODE_LINEAR,
        VK_SAMPLER_ADDRESS_MODE_REPEAT, VK_SAMPLER_ADDRESS_MODE_REPEAT,
        VK_SAMPLER_ADDRESS_MODE_REPEAT, 0.0F, VK_FALSE, 1.0F, VK_FALSE,
        VK_COMPARE_OP_ALWAYS, 0.0F, VK_LOD_CLAMP_NONE, VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK,
        VK_FALSE};
    if (vkCreateSampler(device_, &info, nullptr, &sampler_) != VK_SUCCESS)
        throw std::runtime_error("create Vulkan sampler");
}

VulkanSampler::~VulkanSampler() {
    if (sampler_) vkDestroySampler(device_, sampler_, nullptr);
}

VulkanDescriptorArena::VulkanDescriptorArena(const VulkanContext& context,
                                             const shader::RootSignature& signature,
                                             const VulkanPipelineLayout& pipeline_layout)
    : device_(context.device()), bindings_(signature.bindings) {
    if (pipeline_layout.set_layouts().empty())
        throw std::invalid_argument("descriptor arena requires at least one set layout");
    std::map<VkDescriptorType, std::uint32_t> counts;
    for (std::size_t index = 0; index < bindings_.size(); ++index) {
        const auto& value = bindings_[index];
        if (!by_name_.emplace(value.name, index).second)
            throw std::invalid_argument("duplicate descriptor name: " + value.name);
        ++counts[descriptor_type(value.descriptor)];
    }
    std::vector<VkDescriptorPoolSize> sizes;
    for (const auto& [type, count] : counts) sizes.push_back({type, count});
    const VkDescriptorPoolCreateInfo pool_info{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, nullptr,
        VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT,
        static_cast<std::uint32_t>(pipeline_layout.set_layouts().size()),
        static_cast<std::uint32_t>(sizes.size()), sizes.data()};
    if (vkCreateDescriptorPool(device_, &pool_info, nullptr, &pool_) != VK_SUCCESS)
        throw std::runtime_error("create Vulkan descriptor pool");
    try {
        sets_.resize(pipeline_layout.set_layouts().size());
        const VkDescriptorSetAllocateInfo allocate{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
            nullptr, pool_, static_cast<std::uint32_t>(pipeline_layout.set_layouts().size()),
            pipeline_layout.set_layouts().data()};
        if (vkAllocateDescriptorSets(device_, &allocate, sets_.data()) != VK_SUCCESS)
            throw std::runtime_error("allocate Vulkan descriptor sets");
    } catch (...) {
        vkDestroyDescriptorPool(device_, pool_, nullptr);
        pool_ = VK_NULL_HANDLE;
        throw;
    }
}

VulkanDescriptorArena::~VulkanDescriptorArena() {
    if (pool_) vkDestroyDescriptorPool(device_, pool_, nullptr);
}

const shader::Binding& VulkanDescriptorArena::binding(std::string_view name) const {
    const auto found = by_name_.find(std::string(name));
    if (found == by_name_.end()) throw std::out_of_range("unknown descriptor: " + std::string(name));
    return bindings_[found->second];
}

void VulkanDescriptorArena::mark_written(std::string_view name) {
    written_.insert_or_assign(std::string(name), true);
}

void VulkanDescriptorArena::write_buffer(std::string_view name, VkBuffer buffer,
                                         VkDeviceSize size, VkDeviceSize offset) {
    const auto& value = binding(name);
    if (value.descriptor != shader::DescriptorKind::constant_buffer &&
        value.descriptor != shader::DescriptorKind::storage_buffer)
        throw std::invalid_argument("descriptor is not a buffer: " + std::string(name));
    if (!buffer || size == 0) throw std::invalid_argument("invalid descriptor buffer");
    const VkDescriptorBufferInfo info{buffer, offset, size};
    const VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr,
        sets_.at(value.set), value.binding, 0, 1, descriptor_type(value.descriptor),
        nullptr, &info, nullptr};
    vkUpdateDescriptorSets(device_, 1, &write, 0, nullptr);
    mark_written(name);
}

void VulkanDescriptorArena::write_image(std::string_view name, VkImageView image,
                                        VkImageLayout layout) {
    const auto& value = binding(name);
    if (value.descriptor != shader::DescriptorKind::sampled_image &&
        value.descriptor != shader::DescriptorKind::storage_image)
        throw std::invalid_argument("descriptor is not an image: " + std::string(name));
    if (!image) throw std::invalid_argument("invalid descriptor image");
    const VkDescriptorImageInfo info{VK_NULL_HANDLE, image, layout};
    const VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr,
        sets_.at(value.set), value.binding, 0, 1, descriptor_type(value.descriptor),
        &info, nullptr, nullptr};
    vkUpdateDescriptorSets(device_, 1, &write, 0, nullptr);
    mark_written(name);
}

void VulkanDescriptorArena::write_sampler(std::string_view name, VkSampler sampler) {
    const auto& value = binding(name);
    if (value.descriptor != shader::DescriptorKind::sampler)
        throw std::invalid_argument("descriptor is not a sampler: " + std::string(name));
    if (!sampler) throw std::invalid_argument("invalid descriptor sampler");
    const VkDescriptorImageInfo info{sampler, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED};
    const VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr,
        sets_.at(value.set), value.binding, 0, 1, descriptor_type(value.descriptor),
        &info, nullptr, nullptr};
    vkUpdateDescriptorSets(device_, 1, &write, 0, nullptr);
    mark_written(name);
}

VkDescriptorSet VulkanDescriptorArena::set(std::uint32_t index) const {
    return sets_.at(index);
}

bool VulkanDescriptorArena::written(std::string_view name) const {
    const auto found = written_.find(std::string(name));
    return found != written_.end() && found->second;
}

} // namespace graph_engine::platform
