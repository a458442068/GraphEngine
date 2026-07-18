#pragma once

#include "graph_engine/async/gpu_completion.hpp"
#include "graph_engine/platform/vulkan_context.hpp"

#include <vulkan/vulkan.h>

#include <cstdint>
#include <memory>
#include <mutex>
#include <span>
#include <vector>

namespace graph_engine::platform {

struct TimelineWait {
    VkSemaphore semaphore = VK_NULL_HANDLE;
    std::uint64_t value = 0;
    VkPipelineStageFlags2 stages = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
};

class VulkanTimelineQueue {
public:
    explicit VulkanTimelineQueue(const VulkanContext& context,
        render::QueueCapability capability = render::QueueCapability::graphics);
    ~VulkanTimelineQueue();
    VulkanTimelineQueue(const VulkanTimelineQueue&) = delete;
    VulkanTimelineQueue& operator=(const VulkanTimelineQueue&) = delete;

    [[nodiscard]] std::uint64_t submit(std::span<const VkCommandBuffer> command_buffers,
                                       std::span<const TimelineWait> waits = {});
    void wait(std::uint64_t value) const;

    [[nodiscard]] auto submit(async::GpuCompletionService& service,
                              std::vector<VkCommandBuffer> command_buffers) {
        return service.submit(
            [this, commands = std::move(command_buffers)] {
                return submit(commands);
            },
            [this](std::uint64_t value) { wait(value); });
    }

    [[nodiscard]] VkSemaphore semaphore() const noexcept { return timeline_; }
    [[nodiscard]] std::uint32_t family() const noexcept { return family_; }

private:
    VkDevice device_ = VK_NULL_HANDLE;
    VkQueue queue_ = VK_NULL_HANDLE;
    VkSemaphore timeline_ = VK_NULL_HANDLE;
    std::uint32_t family_ = VK_QUEUE_FAMILY_IGNORED;
    std::shared_ptr<std::mutex> submit_mutex_;
    std::uint64_t next_value_ = 0;
};

} // namespace graph_engine::platform
