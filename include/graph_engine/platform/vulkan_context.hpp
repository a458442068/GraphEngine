#pragma once

#include "graph_engine/render/executor_graph.hpp"

#include <vulkan/vulkan.h>

#include <array>
#include <memory>
#include <mutex>
#include <string>

namespace graph_engine::platform {

class VulkanContext {
public:
    VulkanContext();
    ~VulkanContext();
    VulkanContext(const VulkanContext&) = delete;
    VulkanContext& operator=(const VulkanContext&) = delete;

    [[nodiscard]] VkInstance instance() const noexcept { return instance_; }
    [[nodiscard]] VkPhysicalDevice physical_device() const noexcept { return physical_device_; }
    [[nodiscard]] VkDevice device() const noexcept { return device_; }
    [[nodiscard]] VkQueue queue(render::QueueCapability capability) const;
    [[nodiscard]] std::uint32_t queue_family(render::QueueCapability capability) const;
    [[nodiscard]] std::shared_ptr<std::mutex> queue_mutex(render::QueueCapability capability) const;
    [[nodiscard]] VkQueue graphics_queue() const { return queue(render::QueueCapability::graphics); }
    [[nodiscard]] std::uint32_t graphics_queue_family() const {
        return queue_family(render::QueueCapability::graphics);
    }
    [[nodiscard]] const render::ExecutorGraph& executors() const noexcept { return executors_; }

private:
    VkInstance instance_ = VK_NULL_HANDLE;
    VkPhysicalDevice physical_device_ = VK_NULL_HANDLE;
    VkDevice device_ = VK_NULL_HANDLE;
    struct QueueSlot {
        VkQueue queue = VK_NULL_HANDLE;
        std::uint32_t family = VK_QUEUE_FAMILY_IGNORED;
        std::shared_ptr<std::mutex> mutex;
    };
    std::array<QueueSlot, 5> queues_{};
    render::ExecutorGraph executors_;
};

} // namespace graph_engine::platform
