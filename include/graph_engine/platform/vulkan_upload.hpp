#pragma once

#include "graph_engine/asset/gltf_importer.hpp"
#include "graph_engine/platform/vma_allocator.hpp"
#include "graph_engine/platform/vulkan_timeline.hpp"

#include <vulkan/vulkan.h>

#include <cstdint>
#include <memory>
#include <vector>

namespace graph_engine::platform {

struct UploadedPrimitive {
    AllocatedBuffer vertices;
    AllocatedBuffer indices;
};

struct UploadedTexture {
    AllocatedImage image;
    VkImageView view = VK_NULL_HANDLE;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
};

class VulkanUpload : public std::enable_shared_from_this<VulkanUpload> {
public:
    VulkanUpload(const VulkanContext& context, const VmaAllocatorOwner& allocator,
                 const asset::UploadBatch& batch);
    ~VulkanUpload();
    VulkanUpload(const VulkanUpload&) = delete;
    VulkanUpload& operator=(const VulkanUpload&) = delete;

    [[nodiscard]] auto submit(async::GpuCompletionService& service, VulkanTimelineQueue& queue) {
        auto self = shared_from_this();
        return service.submit(
            [self, &queue] {
                return queue.submit(std::span<const VkCommandBuffer>(&self->command_buffer_, 1));
            },
            [self, &queue](std::uint64_t value) {
                queue.wait(value);
                self->release_staging();
            });
    }

    [[nodiscard]] const std::vector<UploadedPrimitive>& primitives() const noexcept {
        return primitives_;
    }
    [[nodiscard]] const std::vector<UploadedTexture>& textures() const noexcept {
        return textures_;
    }
    [[nodiscard]] bool staging_released() const noexcept { return staging_.buffer == VK_NULL_HANDLE; }

private:
    void release_staging() noexcept;
    void release() noexcept;

    VkDevice device_ = VK_NULL_HANDLE;
    const VmaAllocatorOwner* allocator_ = nullptr;
    VkCommandPool command_pool_ = VK_NULL_HANDLE;
    VkCommandBuffer command_buffer_ = VK_NULL_HANDLE;
    AllocatedBuffer staging_;
    std::vector<UploadedPrimitive> primitives_;
    std::vector<UploadedTexture> textures_;
};

[[nodiscard]] std::shared_ptr<VulkanUpload> prepare_upload(
    const VulkanContext& context, const VmaAllocatorOwner& allocator,
    const asset::UploadBatch& batch);

} // namespace graph_engine::platform
