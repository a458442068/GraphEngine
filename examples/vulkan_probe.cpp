#include "graph_engine/platform/vulkan_context.hpp"

#include <exception>
#include <iostream>

int main() {
    try {
        graph_engine::platform::VulkanContext context;
        std::cout << "Vulkan executor vertices: " << context.executors().kernel().vertices().size() << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
