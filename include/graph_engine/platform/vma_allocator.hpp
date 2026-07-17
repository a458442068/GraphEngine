#pragma once

#include "graph_engine/platform/vulkan_context.hpp"
#include "graph_engine/render/physical_resource_plan.hpp"

#include <vk_mem_alloc.h>

#include <cstddef>
#include <span>
#include <vector>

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
                                                VmaMemoryUsage memory_usage,
                                                VmaAllocationCreateFlags flags = 0) const;
    [[nodiscard]] AllocatedImage create_image(const VkImageCreateInfo& image,
                                              VmaMemoryUsage memory_usage) const;
    void destroy(AllocatedBuffer buffer) const noexcept;
    void destroy(AllocatedImage image) const noexcept;
    void copy_to(AllocatedBuffer buffer, std::span<const std::byte> bytes,
                 VkDeviceSize offset = 0) const;
    [[nodiscard]] VmaAllocator get() const noexcept { return allocator_; }

private:
    VmaAllocator allocator_ = VK_NULL_HANDLE;
};

struct RealizedResource {
    render::VirtualResourceId resource = 0;
    render::ResourceKind kind = render::ResourceKind::buffer;
    VkBuffer buffer = VK_NULL_HANDLE;
    VkImage image = VK_NULL_HANDLE;
    std::uint32_t allocation = render::PhysicalResourceBinding::imported_allocation;
    bool imported = false;
};

class VmaResourceArena {
public:
    VmaResourceArena(const VulkanContext& context, const VmaAllocatorOwner& allocator,
                     const render::RenderGraph& graph,
                     const render::PhysicalResourcePlan& plan);
    ~VmaResourceArena();
    VmaResourceArena(const VmaResourceArena&) = delete;
    VmaResourceArena& operator=(const VmaResourceArena&) = delete;

    void bind_imported_buffer(render::VirtualResourceId resource, VkBuffer buffer);
    void bind_imported_image(render::VirtualResourceId resource, VkImage image);
    [[nodiscard]] const RealizedResource& resource(render::VirtualResourceId id) const;
    [[nodiscard]] const std::vector<RealizedResource>& resources() const noexcept {
        return resources_;
    }

private:
    void release() noexcept;

    VkDevice device_ = VK_NULL_HANDLE;
    VmaAllocator allocator_ = VK_NULL_HANDLE;
    std::vector<VmaAllocation> allocations_;
    std::vector<RealizedResource> resources_;
};

} // namespace graph_engine::platform
