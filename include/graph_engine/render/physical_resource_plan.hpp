#pragma once

#include "graph_engine/render/render_graph.hpp"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <unordered_map>
#include <vector>

namespace graph_engine::render {

enum class PhysicalUsage : std::uint32_t {
    none = 0,
    shader_read = 1U << 0U,
    shader_write = 1U << 1U,
    color_attachment = 1U << 2U,
    depth_attachment = 1U << 3U,
    transfer_source = 1U << 4U,
    transfer_destination = 1U << 5U
};

constexpr PhysicalUsage operator|(PhysicalUsage lhs, PhysicalUsage rhs) noexcept {
    return static_cast<PhysicalUsage>(static_cast<std::uint32_t>(lhs) |
                                      static_cast<std::uint32_t>(rhs));
}

constexpr PhysicalUsage& operator|=(PhysicalUsage& lhs, PhysicalUsage rhs) noexcept {
    lhs = lhs | rhs;
    return lhs;
}

constexpr bool has_usage(PhysicalUsage value, PhysicalUsage flag) noexcept {
    return (static_cast<std::uint32_t>(value) & static_cast<std::uint32_t>(flag)) != 0;
}

struct PhysicalResourceBinding {
    static constexpr std::uint32_t imported_allocation = std::numeric_limits<std::uint32_t>::max();
    VirtualResourceId resource = 0;
    std::uint32_t allocation = imported_allocation;
    PhysicalUsage usage = PhysicalUsage::none;
};

struct PhysicalAllocationPlan {
    std::uint32_t alias_slot = 0;
    ResourceKind kind = ResourceKind::buffer;
    std::uint64_t declared_size = 0;
    std::uint32_t binding_count = 0;
};

struct PhysicalResourcePlan {
    std::vector<PhysicalAllocationPlan> allocations;
    std::vector<PhysicalResourceBinding> bindings;
};

inline PhysicalUsage physical_usage(const ResourceUse& use) {
    switch (use.state) {
    case ResourceState::shader_read:
        return use.access == Access::read ? PhysicalUsage::shader_read : PhysicalUsage::shader_write;
    case ResourceState::color_attachment: return PhysicalUsage::color_attachment;
    case ResourceState::depth_attachment: return PhysicalUsage::depth_attachment;
    case ResourceState::transfer_source: return PhysicalUsage::transfer_source;
    case ResourceState::transfer_destination: return PhysicalUsage::transfer_destination;
    case ResourceState::present: return PhysicalUsage::none;
    case ResourceState::undefined: break;
    }
    throw std::invalid_argument("undefined state cannot contribute physical usage");
}

inline PhysicalResourcePlan plan_physical_resources(const RenderGraph& graph,
                                                      const CompiledRenderGraph& compiled) {
    PhysicalResourcePlan result;
    std::unordered_map<VirtualResourceId, PhysicalUsage> usages;
    for (const auto pass_id : compiled.schedule)
        for (const auto& use : graph.get_pass(pass_id).uses) usages[use.resource] |= physical_usage(use);

    std::unordered_map<std::uint32_t, std::uint32_t> allocation_by_slot;
    for (const auto& lifetime : compiled.lifetimes) {
        const auto& resource = graph.get_resource(lifetime.resource);
        PhysicalResourceBinding binding{.resource = lifetime.resource, .usage = usages[lifetime.resource]};
        if (!resource.imported) {
            const auto [position, inserted] = allocation_by_slot.try_emplace(
                lifetime.alias_slot, static_cast<std::uint32_t>(result.allocations.size()));
            if (inserted) {
                result.allocations.push_back({lifetime.alias_slot, resource.kind, resource.size, 0});
            }
            auto& allocation = result.allocations[position->second];
            if (allocation.kind != resource.kind)
                throw std::logic_error("alias slot contains incompatible resource kinds");
            allocation.declared_size = std::max(allocation.declared_size, resource.size);
            ++allocation.binding_count;
            binding.allocation = position->second;
        }
        result.bindings.push_back(binding);
    }
    return result;
}

} // namespace graph_engine::render
