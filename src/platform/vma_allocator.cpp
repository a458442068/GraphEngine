#define VMA_IMPLEMENTATION
#include "graph_engine/platform/vma_allocator.hpp"

#include <stdexcept>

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
                                                  VmaMemoryUsage memory_usage) const {
    const VkBufferCreateInfo buffer{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, nullptr, 0, size, usage,
                                     VK_SHARING_MODE_EXCLUSIVE, 0, nullptr};
    VmaAllocationCreateInfo allocation{};
    allocation.usage = memory_usage;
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

} // namespace graph_engine::platform
