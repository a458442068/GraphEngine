#pragma once

#include "graph_engine/render/executor_graph.hpp"

#include <cstdint>
#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

namespace graph_engine::render {

enum class ResourceState : std::uint8_t {
    undefined,
    shader_read,
    color_attachment,
    depth_attachment,
    transfer_source,
    transfer_destination,
    present
};

struct ResourceRecord {
    static constexpr std::string_view persistent_name = "graph_engine.render.ResourceRecord";
    static constexpr std::uint32_t schema_version = 1;
    std::uint64_t version = 0;
    std::uint64_t size = 0;
    ResourceState state = ResourceState::undefined;
    VertexHandle executor{};
    std::uint32_t queue_family = 0;
    bool imported = false;
};

struct StateTransition {
    VertexHandle resource;
    ResourceState before;
    ResourceState after;
    std::uint32_t source_queue;
    std::uint32_t target_queue;
    std::uint64_t timeline_value;
};

class ResourceGraph {
public:
    VertexHandle create(std::string name, ResourceRecord resource, Uuid uuid = Uuid::random()) {
        const auto vertex = kernel_.add_vertex(std::move(name), uuid);
        kernel_.set_component(vertex, resource);
        return vertex;
    }

    StateTransition transition(VertexHandle resource, ResourceState state,
                               std::uint32_t queue_family) {
        return transition_at(resource, state, queue_family, timeline_ + 1);
    }

    StateTransition transition_at(VertexHandle resource, ResourceState state,
                                  std::uint32_t queue_family, std::uint64_t timeline_value) {
        if (timeline_value < timeline_) throw std::invalid_argument("resource timeline moved backwards");
        auto record = kernel_.component<ResourceRecord>(resource);
        StateTransition result{resource, record.state, state, record.queue_family, queue_family,
                               timeline_value};
        record.state = state;
        record.queue_family = queue_family;
        ++record.version;
        kernel_.set_component(resource, record);
        history_.push_back(result);
        timeline_ = std::max(timeline_, timeline_value);
        return result;
    }

    [[nodiscard]] ResourceRecord record(VertexHandle resource) const {
        return kernel_.component<ResourceRecord>(resource);
    }
    [[nodiscard]] const std::vector<StateTransition>& history() const noexcept { return history_; }
    [[nodiscard]] GraphKernel& kernel() noexcept { return kernel_; }
    [[nodiscard]] const GraphKernel& kernel() const noexcept { return kernel_; }

private:
    GraphKernel kernel_;
    std::vector<StateTransition> history_;
    std::uint64_t timeline_ = 0;
};

} // namespace graph_engine::render
