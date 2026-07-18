#pragma once

#include "graph_engine/render/render_graph.hpp"

#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <stdexcept>
#include <vector>

namespace graph_engine::render {

inline std::vector<StateTransition> record_submission(
    ResourceGraph& resources, const RenderGraph& graph, const CompiledRenderGraph& compiled,
    std::span<const VertexHandle> physical_resources,
    const std::function<std::uint32_t(QueueCapability)>& queue_family,
    std::uint64_t timeline_value) {
    struct FinalUse {
        ResourceState state;
        QueueCapability queue;
    };
    std::vector<std::optional<FinalUse>> final(physical_resources.size());
    for (const auto pass_id : compiled.schedule) {
        const auto& pass = graph.get_pass(pass_id);
        for (const auto& use : pass.uses) {
            if (use.resource >= final.size())
                throw std::out_of_range("physical resource mapping is incomplete");
            final[use.resource] = FinalUse{use.state, pass.queue};
        }
    }
    std::vector<StateTransition> result;
    for (std::size_t index = 0; index < final.size(); ++index) if (final[index]) {
        if (!physical_resources[index]) throw std::invalid_argument("physical resource handle is empty");
        result.push_back(resources.transition_at(physical_resources[index], final[index]->state,
            queue_family(final[index]->queue), timeline_value));
    }
    return result;
}

} // namespace graph_engine::render
