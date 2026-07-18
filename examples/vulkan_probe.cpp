#include "graph_engine/platform/vulkan_context.hpp"

#include <exception>
#include <iostream>

int main() {
    try {
        graph_engine::platform::VulkanContext context({.enable_validation = true});
        std::cout << "Vulkan executor vertices: " << context.executors().kernel().vertices().size() << '\n';
        context.shutdown_and_validate();
        std::cout << "Vulkan validation errors: " << context.validation_error_count() << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
