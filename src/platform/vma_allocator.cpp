#define VMA_IMPLEMENTATION
#include "graph_engine/platform/vma_allocator.hpp"

#include <stdexcept>
#include <string>
#include <vector>

namespace graph_engine::platform {

VmaAllocatorOwner::VmaAllocatorOwner(const VulkanContext& context) {
    VmaAllocatorCreateInfo info{};
    info.physicalDevice = context.physical_device();
    info.device = context.device();
    info.instance = context.instance();
    info.vulkanApiVersion = VK_API_VERSION_1_4;
    if (vmaCreateAllocator(&info, &allocator_) != VK_SUCCESS) throw std::runtime_error("create VMA allocator");
}

VmaAllocatorOwner::~VmaAllocatorOwner() {
    if (allocator_) vmaDestroyAllocator(allocator_);
}

AllocatedBuffer VmaAllocatorOwner::create_buffer(VkDeviceSize size, VkBufferUsageFlags usage,
                                                  VmaMemoryUsage memory_usage,
                                                  VmaAllocationCreateFlags flags) const {
    const VkBufferCreateInfo buffer{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, nullptr, 0, size, usage,
                                     VK_SHARING_MODE_EXCLUSIVE, 0, nullptr};
    VmaAllocationCreateInfo allocation{};
    allocation.usage = memory_usage;
    allocation.flags = flags;
    AllocatedBuffer result{.size = size};
    if (vmaCreateBuffer(allocator_, &buffer, &allocation, &result.buffer, &result.allocation, nullptr) != VK_SUCCESS)
        throw std::runtime_error("allocate Vulkan buffer");
    return result;
}

AllocatedImage VmaAllocatorOwner::create_image(const VkImageCreateInfo& image,
                                                VmaMemoryUsage memory_usage) const {
    VmaAllocationCreateInfo allocation{};
    allocation.usage = memory_usage;
    AllocatedImage result;
    if (vmaCreateImage(allocator_, &image, &allocation, &result.image, &result.allocation, nullptr) != VK_SUCCESS)
        throw std::runtime_error("allocate Vulkan image");
    return result;
}

void VmaAllocatorOwner::destroy(AllocatedBuffer buffer) const noexcept {
    if (buffer.buffer) vmaDestroyBuffer(allocator_, buffer.buffer, buffer.allocation);
}

void VmaAllocatorOwner::destroy(AllocatedImage image) const noexcept {
    if (image.image) vmaDestroyImage(allocator_, image.image, image.allocation);
}

void VmaAllocatorOwner::copy_to(AllocatedBuffer buffer, std::span<const std::byte> bytes,
                                VkDeviceSize offset) const {
    if (offset + bytes.size() > buffer.size) throw std::out_of_range("buffer upload is out of bounds");
    if (vmaCopyMemoryToAllocation(allocator_, bytes.data(), buffer.allocation, offset,
                                  bytes.size()) != VK_SUCCESS)
        throw std::runtime_error("copy to Vulkan allocation");
}

namespace {

VkFormat vk_format(render::PixelFormat format) {
    switch (format) {
    case render::PixelFormat::rgba8_unorm: return VK_FORMAT_R8G8B8A8_UNORM;
    case render::PixelFormat::rgba8_srgb: return VK_FORMAT_R8G8B8A8_SRGB;
    case render::PixelFormat::rgba16_sfloat: return VK_FORMAT_R16G16B16A16_SFLOAT;
    case render::PixelFormat::d32_sfloat: return VK_FORMAT_D32_SFLOAT;
    case render::PixelFormat::undefined: break;
    }
    throw std::invalid_argument("virtual image has no Vulkan format");
}

VkBufferUsageFlags buffer_usage(render::PhysicalUsage usage) {
    VkBufferUsageFlags result = 0;
    if (render::has_usage(usage, render::PhysicalUsage::shader_read) ||
        render::has_usage(usage, render::PhysicalUsage::shader_write))
        result |= VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    if (render::has_usage(usage, render::PhysicalUsage::transfer_source))
        result |= VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    if (render::has_usage(usage, render::PhysicalUsage::transfer_destination))
        result |= VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    if (result == 0) throw std::invalid_argument("owned buffer has no physical usage");
    return result;
}

VkImageUsageFlags image_usage(render::PhysicalUsage usage) {
    VkImageUsageFlags result = 0;
    if (render::has_usage(usage, render::PhysicalUsage::shader_read))
        result |= VK_IMAGE_USAGE_SAMPLED_BIT;
    if (render::has_usage(usage, render::PhysicalUsage::shader_write))
        result |= VK_IMAGE_USAGE_STORAGE_BIT;
    if (render::has_usage(usage, render::PhysicalUsage::color_attachment))
        result |= VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    if (render::has_usage(usage, render::PhysicalUsage::depth_attachment))
        result |= VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    if (render::has_usage(usage, render::PhysicalUsage::transfer_source))
        result |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    if (render::has_usage(usage, render::PhysicalUsage::transfer_destination))
        result |= VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    if (result == 0) throw std::invalid_argument("owned image has no physical usage");
    return result;
}

VkDeviceSize align_up(VkDeviceSize value, VkDeviceSize alignment) {
    return (value + alignment - 1) & ~(alignment - 1);
}

} // namespace

VmaResourceArena::VmaResourceArena(const VulkanContext& context,
                                   const VmaAllocatorOwner& allocator,
                                   const render::RenderGraph& graph,
                                   const render::PhysicalResourcePlan& plan)
    : device_(context.device()), allocator_(allocator.get()), allocations_(plan.allocations.size()) {
    struct Requirements {
        VkDeviceSize size = 0;
        VkDeviceSize alignment = 1;
        std::uint32_t memory_types = ~std::uint32_t{};
        bool populated = false;
    };
    std::vector<Requirements> requirements(plan.allocations.size());
    resources_.reserve(plan.bindings.size());
    try {
        for (const auto& binding : plan.bindings) {
            const auto& description = graph.get_resource(binding.resource);
            RealizedResource realized{.resource = binding.resource, .kind = description.kind,
                                      .allocation = binding.allocation,
                                      .imported = description.imported};
            if (!description.imported) {
                const bool aliased = plan.allocations.at(binding.allocation).binding_count > 1;
                VkMemoryRequirements memory{};
                if (description.kind == render::ResourceKind::buffer) {
                    const VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, nullptr, 0,
                        description.size, buffer_usage(binding.usage), VK_SHARING_MODE_EXCLUSIVE, 0, nullptr};
                    if (vkCreateBuffer(device_, &info, nullptr, &realized.buffer) != VK_SUCCESS)
                        throw std::runtime_error("create render graph buffer");
                    vkGetBufferMemoryRequirements(device_, realized.buffer, &memory);
                } else {
                    const VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, nullptr,
                        aliased ? static_cast<VkImageCreateFlags>(VK_IMAGE_CREATE_ALIAS_BIT)
                                : VkImageCreateFlags{},
                        VK_IMAGE_TYPE_2D,
                        vk_format(description.format),
                        {description.width, description.height, 1}, description.mip_levels,
                        description.array_layers, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL,
                        image_usage(binding.usage), VK_SHARING_MODE_EXCLUSIVE, 0, nullptr,
                        VK_IMAGE_LAYOUT_UNDEFINED};
                    if (vkCreateImage(device_, &info, nullptr, &realized.image) != VK_SUCCESS)
                        throw std::runtime_error("create render graph image");
                    vkGetImageMemoryRequirements(device_, realized.image, &memory);
                }
                auto& aggregate = requirements[binding.allocation];
                aggregate.alignment = std::max(aggregate.alignment, memory.alignment);
                aggregate.size = std::max(aggregate.size, memory.size);
                aggregate.memory_types &= memory.memoryTypeBits;
                aggregate.populated = true;
            }
            resources_.push_back(realized);
        }

        for (std::size_t index = 0; index < requirements.size(); ++index) {
            auto requirement = requirements[index];
            if (!requirement.populated || requirement.memory_types == 0)
                throw std::runtime_error("alias slot has incompatible Vulkan memory requirements");
            const VkMemoryRequirements memory{align_up(requirement.size, requirement.alignment),
                                               requirement.alignment, requirement.memory_types};
            VmaAllocationCreateInfo info{};
            info.flags = plan.allocations[index].binding_count > 1
                ? static_cast<VmaAllocationCreateFlags>(VMA_ALLOCATION_CREATE_CAN_ALIAS_BIT)
                : VmaAllocationCreateFlags{};
            info.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
            if (vmaAllocateMemory(allocator_, &memory, &info, &allocations_[index], nullptr) != VK_SUCCESS)
                throw std::runtime_error("allocate render graph alias slot");
        }
        for (auto& realized : resources_) {
            if (realized.imported) continue;
            const auto allocation = allocations_.at(realized.allocation);
            const auto result = realized.kind == render::ResourceKind::buffer
                ? vmaBindBufferMemory(allocator_, allocation, realized.buffer)
                : vmaBindImageMemory(allocator_, allocation, realized.image);
            if (result != VK_SUCCESS) throw std::runtime_error("bind render graph resource memory");
        }
    } catch (...) {
        release();
        throw;
    }
}

VmaResourceArena::~VmaResourceArena() { release(); }

void VmaResourceArena::release() noexcept {
    for (const auto& resource : resources_) {
        if (resource.imported) continue;
        if (resource.buffer) vkDestroyBuffer(device_, resource.buffer, nullptr);
        if (resource.image) vkDestroyImage(device_, resource.image, nullptr);
    }
    resources_.clear();
    for (const auto allocation : allocations_) if (allocation) vmaFreeMemory(allocator_, allocation);
    allocations_.clear();
}

void VmaResourceArena::bind_imported_buffer(render::VirtualResourceId id, VkBuffer buffer) {
    auto& value = const_cast<RealizedResource&>(resource(id));
    if (!value.imported || value.kind != render::ResourceKind::buffer)
        throw std::invalid_argument("resource is not an imported buffer");
    value.buffer = buffer;
}

void VmaResourceArena::bind_imported_image(render::VirtualResourceId id, VkImage image) {
    auto& value = const_cast<RealizedResource&>(resource(id));
    if (!value.imported || value.kind != render::ResourceKind::image_2d)
        throw std::invalid_argument("resource is not an imported image");
    value.image = image;
}

const RealizedResource& VmaResourceArena::resource(render::VirtualResourceId id) const {
    const auto position = std::ranges::find_if(resources_, [id](const auto& value) {
        return value.resource == id;
    });
    if (position == resources_.end()) throw std::out_of_range("resource is not part of the arena");
    return *position;
}

} // namespace graph_engine::platform
