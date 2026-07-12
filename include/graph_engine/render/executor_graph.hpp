#pragma once

#include "graph_engine/graph/kernel.hpp"

#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>

namespace graph_engine::render {

enum class ExecutorKind : std::uint8_t { adapter, device, node, queue, swap_chain, service };
enum class QueueCapability : std::uint8_t { none, graphics, compute, transfer, present };

struct ExecutorNode {
    static constexpr std::string_view persistent_name = "graph_engine.render.ExecutorNode";
    static constexpr std::uint32_t schema_version = 1;
    ExecutorKind kind = ExecutorKind::adapter;
    QueueCapability capability = QueueCapability::none;
    std::uint32_t family_index = 0;
    std::uint32_t queue_index = 0;
};

class ExecutorGraph {
public:
    VertexHandle add(std::string name, ExecutorNode node, VertexHandle owner = {},
                     Uuid uuid = Uuid::random()) {
        if (owner && !valid_ownership(kernel_.component<ExecutorNode>(owner).kind, node.kind)) {
            throw std::invalid_argument("invalid executor ownership relationship");
        }
        const auto vertex = kernel_.add_vertex(std::move(name), uuid, owner);
        kernel_.set_component(vertex, node);
        return vertex;
    }

    EdgeHandle connect(VertexHandle source, VertexHandle target, std::uint64_t bandwidth,
                       bool synchronized) {
        return kernel_.add_edge(source, target,
                                {.relation = Relation::transfer,
                                 .bandwidth = bandwidth,
                                 .synchronized = synchronized});
    }

    [[nodiscard]] const GraphKernel& kernel() const noexcept { return kernel_; }
    [[nodiscard]] GraphKernel& kernel() noexcept { return kernel_; }

private:
    static bool valid_ownership(ExecutorKind parent, ExecutorKind child) {
        switch (child) {
        case ExecutorKind::adapter: return false;
        case ExecutorKind::device: return parent == ExecutorKind::adapter;
        case ExecutorKind::node: return parent == ExecutorKind::device;
        case ExecutorKind::queue: return parent == ExecutorKind::node;
        case ExecutorKind::swap_chain: return parent == ExecutorKind::queue;
        case ExecutorKind::service:
            return parent == ExecutorKind::queue || parent == ExecutorKind::swap_chain;
        }
        return false;
    }

    GraphKernel kernel_;
};

} // namespace graph_engine::render
