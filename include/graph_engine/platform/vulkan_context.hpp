#pragma once

#include "graph_engine/render/executor_graph.hpp"

#include <vulkan/vulkan.h>

#include <array>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace graph_engine::platform {

struct VulkanContextOptions {
    bool enable_validation = false;
};

struct VulkanValidationMessage {
    VkDebugUtilsMessageSeverityFlagBitsEXT severity{};
    VkDebugUtilsMessageTypeFlagsEXT type{};
    std::int32_t id = 0;
    std::string name;
    std::string message;
};

class VulkanContext {
public:
    explicit VulkanContext(VulkanContextOptions options = {});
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
    [[nodiscard]] bool validation_enabled() const noexcept { return validation_enabled_; }
    [[nodiscard]] std::vector<VulkanValidationMessage> validation_messages() const;
    [[nodiscard]] std::size_t validation_error_count() const;
    void throw_if_validation_errors() const;
    void shutdown_and_validate();

private:
    static VKAPI_ATTR VkBool32 VKAPI_CALL validation_callback(
        VkDebugUtilsMessageSeverityFlagBitsEXT severity,
        VkDebugUtilsMessageTypeFlagsEXT type,
        const VkDebugUtilsMessengerCallbackDataEXT* callback_data, void* user_data);
    void destroy() noexcept;

    VkInstance instance_ = VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT debug_messenger_ = VK_NULL_HANDLE;
    VkPhysicalDevice physical_device_ = VK_NULL_HANDLE;
    VkDevice device_ = VK_NULL_HANDLE;
    bool validation_enabled_ = false;
    mutable std::mutex validation_mutex_;
    std::vector<VulkanValidationMessage> validation_messages_;
    struct QueueSlot {
        VkQueue queue = VK_NULL_HANDLE;
        std::uint32_t family = VK_QUEUE_FAMILY_IGNORED;
        std::shared_ptr<std::mutex> mutex;
    };
    std::array<QueueSlot, 5> queues_{};
    render::ExecutorGraph executors_;
};

} // namespace graph_engine::platform
