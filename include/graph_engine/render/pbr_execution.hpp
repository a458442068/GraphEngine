#pragma once

#include "graph_engine/render/pbr_pipeline.hpp"

#include <stdexcept>
#include <unordered_map>
#include <vector>

namespace graph_engine::render {

enum class PbrPassKind : std::uint8_t {
    shadow,
    depth_prepass,
    forward,
    sky,
    tone_mapping,
    imgui,
    present
};

struct PbrPassCommand {
    PassId pass = invalid_pass;
    PbrPassKind kind = PbrPassKind::shadow;
    QueueCapability queue = QueueCapability::none;
    std::vector<std::size_t> barriers_before;
    std::vector<std::size_t> barriers_after;
};

inline std::vector<PbrPassCommand> plan_pbr_commands(const PbrPipeline& pipeline,
                                                      const CompiledRenderGraph& compiled) {
    const std::unordered_map<PassId, PbrPassKind> kinds{
        {pipeline.shadow, PbrPassKind::shadow},
        {pipeline.depth_prepass, PbrPassKind::depth_prepass},
        {pipeline.forward, PbrPassKind::forward},
        {pipeline.sky, PbrPassKind::sky},
        {pipeline.tone_mapping, PbrPassKind::tone_mapping},
        {pipeline.imgui, PbrPassKind::imgui},
        {pipeline.present, PbrPassKind::present}};
    std::vector<PbrPassCommand> result;
    result.reserve(compiled.schedule.size());
    for (const auto pass : compiled.schedule) {
        const auto kind = kinds.find(pass);
        if (kind == kinds.end()) throw std::invalid_argument("compiled graph is not the PBR template");
        result.push_back({pass, kind->second, pipeline.graph.get_pass(pass).queue, {}, {}});
    }
    if (result.size() != kinds.size()) throw std::invalid_argument("PBR command plan is incomplete");
    for (std::size_t index = 0; index < compiled.barriers.size(); ++index) {
        const auto& barrier = compiled.barriers[index];
        for (auto& command : result) {
            if (command.pass == barrier.before_pass) command.barriers_before.push_back(index);
            if (barrier.release_acquire && command.pass == barrier.source_pass)
                command.barriers_after.push_back(index);
        }
    }
    return result;
}

} // namespace graph_engine::render
