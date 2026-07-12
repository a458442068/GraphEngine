#include "graph_engine/platform/vulkan_context.hpp"

#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

namespace graph_engine::platform {
namespace {

void check(VkResult result, const char* operation) {
    if (result != VK_SUCCESS) throw std::runtime_error(std::string(operation) + " failed: " + std::to_string(result));
}

bool has_instance_extension(const char* name) {
    std::uint32_t count = 0;
    check(vkEnumerateInstanceExtensionProperties(nullptr, &count, nullptr), "enumerate instance extensions");
    std::vector<VkExtensionProperties> extensions(count);
    check(vkEnumerateInstanceExtensionProperties(nullptr, &count, extensions.data()), "enumerate instance extensions");
    return std::ranges::any_of(extensions, [&](const auto& extension) {
        return std::string_view(extension.extensionName) == name;
    });
}

render::QueueCapability capability(VkQueueFlags flags) {
    if (flags & VK_QUEUE_GRAPHICS_BIT) return render::QueueCapability::graphics;
    if (flags & VK_QUEUE_COMPUTE_BIT) return render::QueueCapability::compute;
    if (flags & VK_QUEUE_TRANSFER_BIT) return render::QueueCapability::transfer;
    return render::QueueCapability::none;
}

} // namespace

VulkanContext::VulkanContext() {
    const bool portability = has_instance_extension(VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME);
    std::vector<const char*> extensions;
    if (portability) extensions.push_back(VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME);
    const VkApplicationInfo application{VK_STRUCTURE_TYPE_APPLICATION_INFO, nullptr, "GraphEngine", 1,
                                        "GraphEngine", 1, VK_API_VERSION_1_4};
    const VkInstanceCreateInfo instance_info{
        VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, nullptr,
        portability ? static_cast<VkInstanceCreateFlags>(VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR)
                    : VkInstanceCreateFlags{},
        &application, 0, nullptr, static_cast<std::uint32_t>(extensions.size()), extensions.data()};
    check(vkCreateInstance(&instance_info, nullptr, &instance_), "create Vulkan instance");

    std::uint32_t physical_count = 0;
    check(vkEnumeratePhysicalDevices(instance_, &physical_count, nullptr), "enumerate physical devices");
    if (physical_count == 0) throw std::runtime_error("no Vulkan physical device");
    std::vector<VkPhysicalDevice> physical_devices(physical_count);
    check(vkEnumeratePhysicalDevices(instance_, &physical_count, physical_devices.data()),
          "enumerate physical devices");

    VertexHandle selected_queue{};
    std::uint32_t selected_family = 0;
    for (std::uint32_t adapter_index = 0; adapter_index < physical_count; ++adapter_index) {
        VkPhysicalDeviceProperties properties{};
        vkGetPhysicalDeviceProperties(physical_devices[adapter_index], &properties);
        const auto adapter = executors_.add("Adapter" + std::to_string(adapter_index),
                                            {.kind = render::ExecutorKind::adapter});
        const auto device = executors_.add(properties.deviceName,
                                           {.kind = render::ExecutorKind::device}, adapter);
        const auto node = executors_.add("Node0", {.kind = render::ExecutorKind::node}, device);
        std::uint32_t family_count = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(physical_devices[adapter_index], &family_count, nullptr);
        std::vector<VkQueueFamilyProperties> families(family_count);
        vkGetPhysicalDeviceQueueFamilyProperties(physical_devices[adapter_index], &family_count, families.data());
        for (std::uint32_t family = 0; family < family_count; ++family) {
            const auto queue = executors_.add("QueueFamily" + std::to_string(family),
                {.kind = render::ExecutorKind::queue, .capability = capability(families[family].queueFlags),
                 .family_index = family}, node);
            if (!selected_queue && (families[family].queueFlags & VK_QUEUE_GRAPHICS_BIT)) {
                physical_device_ = physical_devices[adapter_index];
                selected_queue = queue;
                selected_family = family;
            }
        }
    }
    if (!physical_device_) throw std::runtime_error("no Vulkan graphics queue");
    const float priority = 1.0F;
    const VkDeviceQueueCreateInfo queue_info{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, nullptr, 0,
                                              selected_family, 1, &priority};
    const VkDeviceCreateInfo device_info{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, nullptr, 0, 1,
                                          &queue_info, 0, nullptr, 0, nullptr, nullptr};
    check(vkCreateDevice(physical_device_, &device_info, nullptr, &device_), "create Vulkan device");
}

VulkanContext::~VulkanContext() {
    if (device_) vkDestroyDevice(device_, nullptr);
    if (instance_) vkDestroyInstance(instance_, nullptr);
}

} // namespace graph_engine::platform
