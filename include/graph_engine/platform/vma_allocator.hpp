#pragma once

#include "graph_engine/platform/vulkan_context.hpp"

#include <vk_mem_alloc.h>

namespace graph_engine::platform {

struct AllocatedBuffer {
    VkBuffer buffer = VK_NULL_HANDLE;
    VmaAllocation allocation = VK_NULL_HANDLE;
    VkDeviceSize size = 0;
};

struct AllocatedImage {
    VkImage image = VK_NULL_HANDLE;
    VmaAllocation allocation = VK_NULL_HANDLE;
};

class VmaAllocatorOwner {
public:
    explicit VmaAllocatorOwner(const VulkanContext& context);
    ~VmaAllocatorOwner();
    VmaAllocatorOwner(const VmaAllocatorOwner&) = delete;
    VmaAllocatorOwner& operator=(const VmaAllocatorOwner&) = delete;

    [[nodiscard]] AllocatedBuffer create_buffer(VkDeviceSize size, VkBufferUsageFlags usage,
                                                VmaMemoryUsage memory_usage) const;
    [[nodiscard]] AllocatedImage create_image(const VkImageCreateInfo& image,
                                              VmaMemoryUsage memory_usage) const;
    void destroy(AllocatedBuffer buffer) const noexcept;
    void destroy(AllocatedImage image) const noexcept;
    [[nodiscard]] VmaAllocator get() const noexcept { return allocator_; }

private:
    VmaAllocator allocator_ = VK_NULL_HANDLE;
};

} // namespace graph_engine::platform
