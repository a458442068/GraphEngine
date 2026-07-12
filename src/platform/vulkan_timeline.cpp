#include "graph_engine/platform/vulkan_timeline.hpp"

#include <stdexcept>
#include <vector>

namespace graph_engine::platform {

VulkanTimelineQueue::VulkanTimelineQueue(const VulkanContext& context)
    : device_(context.device()), queue_(context.graphics_queue()) {
    const VkSemaphoreTypeCreateInfo type{VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO, nullptr,
        VK_SEMAPHORE_TYPE_TIMELINE, 0};
    const VkSemaphoreCreateInfo info{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, &type, 0};
    if (vkCreateSemaphore(device_, &info, nullptr, &timeline_) != VK_SUCCESS)
        throw std::runtime_error("create Vulkan timeline semaphore");
}

VulkanTimelineQueue::~VulkanTimelineQueue() {
    if (timeline_) vkDestroySemaphore(device_, timeline_, nullptr);
}

std::uint64_t VulkanTimelineQueue::submit(std::span<const VkCommandBuffer> command_buffers) {
    std::lock_guard lock(submit_mutex_);
    const auto value = ++next_value_;
    std::vector<VkCommandBufferSubmitInfo> commands;
    commands.reserve(command_buffers.size());
    for (const auto command : command_buffers)
        commands.push_back({VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO, nullptr, command, 0});
    const VkSemaphoreSubmitInfo signal{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO, nullptr, timeline_,
        value, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, 0};
    const VkSubmitInfo2 submit_info{VK_STRUCTURE_TYPE_SUBMIT_INFO_2, nullptr, 0,
        0, nullptr, static_cast<std::uint32_t>(commands.size()), commands.data(), 1, &signal};
    if (vkQueueSubmit2(queue_, 1, &submit_info, VK_NULL_HANDLE) != VK_SUCCESS)
        throw std::runtime_error("submit Vulkan timeline work");
    return value;
}

void VulkanTimelineQueue::wait(std::uint64_t value) const {
    const VkSemaphoreWaitInfo info{VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO, nullptr, 0,
        1, &timeline_, &value};
    if (vkWaitSemaphores(device_, &info, UINT64_MAX) != VK_SUCCESS)
        throw std::runtime_error("wait for Vulkan timeline semaphore");
}

} // namespace graph_engine::platform
