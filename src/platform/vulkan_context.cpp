#include "graph_engine/platform/vulkan_context.hpp"

#include <algorithm>
#include <cstdint>
#include <memory>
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
    VkPhysicalDeviceVulkan12Features supported_12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
    VkPhysicalDeviceVulkan13Features supported_13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    supported_12.pNext = &supported_13;
    VkPhysicalDeviceFeatures2 supported{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &supported_12};
    vkGetPhysicalDeviceFeatures2(physical_device_, &supported);
    if (!supported_12.timelineSemaphore || !supported_13.synchronization2 ||
        !supported_13.dynamicRendering)
        throw std::runtime_error("Vulkan timeline semaphores, synchronization2 and dynamic rendering are required");
    VkPhysicalDeviceVulkan12Features requested_12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
    VkPhysicalDeviceVulkan13Features requested_13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    requested_12.timelineSemaphore = VK_TRUE;
    requested_12.pNext = &requested_13;
    requested_13.synchronization2 = VK_TRUE;
    requested_13.dynamicRendering = VK_TRUE;
    std::uint32_t selected_family_count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(physical_device_, &selected_family_count, nullptr);
    std::vector<VkQueueFamilyProperties> selected_families(selected_family_count);
    vkGetPhysicalDeviceQueueFamilyProperties(physical_device_, &selected_family_count,
                                              selected_families.data());
    auto find_family = [&](VkQueueFlags required, VkQueueFlags excluded,
                           std::uint32_t fallback) {
        for (std::uint32_t family = 0; family < selected_families.size(); ++family)
            if ((selected_families[family].queueFlags & required) == required &&
                (selected_families[family].queueFlags & excluded) == 0) return family;
        return fallback;
    };
    const auto compute_family = find_family(VK_QUEUE_COMPUTE_BIT, VK_QUEUE_GRAPHICS_BIT,
        (selected_families[selected_family].queueFlags & VK_QUEUE_COMPUTE_BIT)
            ? selected_family : find_family(VK_QUEUE_COMPUTE_BIT, 0, selected_family));
    const auto transfer_family = find_family(VK_QUEUE_TRANSFER_BIT,
        VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT,
        (selected_families[compute_family].queueFlags & VK_QUEUE_TRANSFER_BIT)
            ? compute_family : selected_family);
    if ((selected_families[compute_family].queueFlags & VK_QUEUE_COMPUTE_BIT) == 0 ||
        (selected_families[transfer_family].queueFlags & VK_QUEUE_TRANSFER_BIT) == 0)
        throw std::runtime_error("Vulkan compute and transfer queues are required");
    std::vector<std::uint32_t> unique_families{selected_family, compute_family, transfer_family};
    std::ranges::sort(unique_families);
    unique_families.erase(std::unique(unique_families.begin(), unique_families.end()),
                          unique_families.end());
    const float priority = 1.0F;
    std::vector<VkDeviceQueueCreateInfo> queue_infos;
    for (const auto family : unique_families)
        queue_infos.push_back({VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, nullptr, 0,
                               family, 1, &priority});
    const VkDeviceCreateInfo device_info{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &requested_12, 0,
        static_cast<std::uint32_t>(queue_infos.size()), queue_infos.data(),
        0, nullptr, 0, nullptr, nullptr};
    check(vkCreateDevice(physical_device_, &device_info, nullptr, &device_), "create Vulkan device");
    auto assign_queue = [&](render::QueueCapability capability_value, std::uint32_t family) {
        auto& slot = queues_[static_cast<std::size_t>(capability_value)];
        slot.family = family;
        vkGetDeviceQueue(device_, family, 0, &slot.queue);
        for (const auto& existing : queues_) if (existing.mutex && existing.family == family) {
            slot.mutex = existing.mutex;
            return;
        }
        slot.mutex = std::make_shared<std::mutex>();
    };
    assign_queue(render::QueueCapability::graphics, selected_family);
    assign_queue(render::QueueCapability::compute, compute_family);
    assign_queue(render::QueueCapability::transfer, transfer_family);
    assign_queue(render::QueueCapability::present, selected_family);
}

VulkanContext::~VulkanContext() {
    if (device_) vkDestroyDevice(device_, nullptr);
    if (instance_) vkDestroyInstance(instance_, nullptr);
}

VkQueue VulkanContext::queue(render::QueueCapability capability_value) const {
    if (capability_value == render::QueueCapability::none)
        throw std::invalid_argument("queue capability cannot be none");
    const auto queue_value = queues_.at(static_cast<std::size_t>(capability_value)).queue;
    if (!queue_value) throw std::out_of_range("queue capability is unavailable");
    return queue_value;
}

std::uint32_t VulkanContext::queue_family(render::QueueCapability capability_value) const {
    if (capability_value == render::QueueCapability::none)
        return VK_QUEUE_FAMILY_IGNORED;
    return queues_.at(static_cast<std::size_t>(capability_value)).family;
}

std::shared_ptr<std::mutex> VulkanContext::queue_mutex(render::QueueCapability capability_value) const {
    if (capability_value == render::QueueCapability::none)
        throw std::invalid_argument("queue capability cannot be none");
    return queues_.at(static_cast<std::size_t>(capability_value)).mutex;
}

} // namespace graph_engine::platform
