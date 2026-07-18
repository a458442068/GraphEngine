#pragma once

#include "graph_engine/render/resource_graph.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <queue>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace graph_engine::render {

using VirtualResourceId = std::uint32_t;
using PassId = std::uint32_t;
inline constexpr PassId invalid_pass = std::numeric_limits<PassId>::max();

enum class Access : std::uint8_t { read, write, attachment };
enum class ResourceKind : std::uint8_t { buffer, image_2d };
enum class PixelFormat : std::uint8_t {
    undefined,
    rgba8_unorm,
    rgba8_srgb,
    rgba16_sfloat,
    d32_sfloat
};

struct VirtualResource {
    std::string name;
    std::uint64_t size = 0;
    bool imported = false;
    bool exported = false;
    ResourceState initial_state = ResourceState::undefined;
    ResourceKind kind = ResourceKind::buffer;
    PixelFormat format = PixelFormat::undefined;
    std::uint32_t width = 1;
    std::uint32_t height = 1;
    std::uint32_t mip_levels = 1;
    std::uint32_t array_layers = 1;
};

struct ResourceUse {
    VirtualResourceId resource;
    Access access;
    ResourceState state;
};

struct Pass {
    std::string name;
    QueueCapability queue = QueueCapability::graphics;
    bool side_effect = false;
    std::vector<ResourceUse> uses;
};

struct Barrier {
    PassId before_pass;
    PassId source_pass;
    VirtualResourceId resource;
    ResourceState before;
    ResourceState after;
    QueueCapability source_queue;
    QueueCapability target_queue;
    bool release_acquire;
};

struct Lifetime {
    VirtualResourceId resource;
    std::size_t first;
    std::size_t last;
    std::uint32_t alias_slot;
};

struct CompiledRenderGraph {
    std::vector<PassId> schedule;
    std::vector<PassId> culled;
    std::vector<Barrier> barriers;
    std::vector<Lifetime> lifetimes;
};

class RenderGraph {
public:
    VirtualResourceId resource(VirtualResource resource) {
        if (resource.name.empty()) throw std::invalid_argument("resource name cannot be empty");
        if (resource.size == 0) throw std::invalid_argument("resource size cannot be zero");
        if (resource.kind == ResourceKind::image_2d &&
            (resource.format == PixelFormat::undefined || resource.width == 0 ||
             resource.height == 0 || resource.mip_levels == 0 || resource.array_layers == 0))
            throw std::invalid_argument("image resource requires format and non-zero dimensions");
        resources_.push_back(std::move(resource));
        return static_cast<VirtualResourceId>(resources_.size() - 1);
    }
    PassId pass(std::string name, QueueCapability queue, bool side_effect = false) {
        if (name.empty()) throw std::invalid_argument("pass name cannot be empty");
        passes_.push_back({std::move(name), queue, side_effect, {}});
        explicit_edges_.emplace_back();
        return static_cast<PassId>(passes_.size() - 1);
    }
    void read(PassId pass_id, VirtualResourceId resource_id,
              ResourceState state = ResourceState::shader_read) {
        use(pass_id, resource_id, Access::read, state);
    }
    void write(PassId pass_id, VirtualResourceId resource_id, ResourceState state) {
        use(pass_id, resource_id, Access::write, state);
    }
    void attachment(PassId pass_id, VirtualResourceId resource_id, ResourceState state) {
        use(pass_id, resource_id, Access::attachment, state);
    }
    void depends_on(PassId dependent, PassId prerequisite) {
        check_pass(dependent); check_pass(prerequisite);
        add_unique(explicit_edges_[prerequisite], dependent);
    }

    [[nodiscard]] const Pass& get_pass(PassId id) const { check_pass(id); return passes_[id]; }
    [[nodiscard]] const VirtualResource& get_resource(VirtualResourceId id) const {
        check_resource(id); return resources_[id];
    }

    [[nodiscard]] CompiledRenderGraph compile() const {
        auto edges = build_hazard_edges();
        const auto live = live_passes(edges);
        CompiledRenderGraph result;
        for (PassId id = 0; id < passes_.size(); ++id) if (!live[id]) result.culled.push_back(id);
        result.schedule = topological(edges, live);
        build_lifetimes_and_barriers(result);
        assign_alias_slots(result.lifetimes);
        return result;
    }

private:
    static void add_unique(std::vector<PassId>& values, PassId value) {
        if (std::find(values.begin(), values.end(), value) == values.end()) values.push_back(value);
    }
    void check_pass(PassId id) const { if (id >= passes_.size()) throw std::out_of_range("invalid pass"); }
    void check_resource(VirtualResourceId id) const {
        if (id >= resources_.size()) throw std::out_of_range("invalid virtual resource");
    }
    void use(PassId pass_id, VirtualResourceId resource_id, Access access, ResourceState state) {
        check_pass(pass_id); check_resource(resource_id);
        if (state == ResourceState::undefined) throw std::invalid_argument("undefined resource use");
        passes_[pass_id].uses.push_back({resource_id, access, state});
    }
    [[nodiscard]] std::vector<std::vector<PassId>> build_hazard_edges() const {
        auto edges = explicit_edges_;
        std::vector<std::optional<PassId>> writer(resources_.size());
        std::vector<std::vector<PassId>> readers(resources_.size());
        for (PassId id = 0; id < passes_.size(); ++id) {
            for (const auto& use_value : passes_[id].uses) {
                if (use_value.access == Access::read) {
                    if (writer[use_value.resource] && *writer[use_value.resource] != id)
                        add_unique(edges[*writer[use_value.resource]], id);
                    readers[use_value.resource].push_back(id);
                } else {
                    if (writer[use_value.resource] && *writer[use_value.resource] != id)
                        add_unique(edges[*writer[use_value.resource]], id);
                    for (const auto reader : readers[use_value.resource])
                        if (reader != id) add_unique(edges[reader], id);
                    readers[use_value.resource].clear();
                    writer[use_value.resource] = id;
                }
            }
        }
        return edges;
    }
    [[nodiscard]] std::vector<bool> live_passes(const std::vector<std::vector<PassId>>& edges) const {
        std::vector<std::vector<PassId>> reverse(passes_.size());
        for (PassId from = 0; from < edges.size(); ++from)
            for (const auto to : edges[from]) reverse[to].push_back(from);
        std::vector<bool> live(passes_.size());
        std::vector<PassId> stack;
        for (PassId id = 0; id < passes_.size(); ++id) {
            bool root = passes_[id].side_effect;
            for (const auto& use_value : passes_[id].uses)
                root = root || (resources_[use_value.resource].exported && use_value.access != Access::read);
            if (root) { live[id] = true; stack.push_back(id); }
        }
        while (!stack.empty()) {
            const auto id = stack.back(); stack.pop_back();
            for (const auto dependency : reverse[id]) if (!live[dependency]) {
                live[dependency] = true; stack.push_back(dependency);
            }
        }
        return live;
    }
    [[nodiscard]] std::vector<PassId> topological(const std::vector<std::vector<PassId>>& edges,
                                                   const std::vector<bool>& live) const {
        std::vector<std::size_t> indegree(passes_.size());
        std::size_t live_count = 0;
        for (PassId from = 0; from < edges.size(); ++from) if (live[from]) {
            ++live_count;
            for (const auto to : edges[from]) if (live[to]) ++indegree[to];
        }
        std::queue<PassId> ready;
        for (PassId id = 0; id < passes_.size(); ++id) if (live[id] && indegree[id] == 0) ready.push(id);
        std::vector<PassId> result;
        while (!ready.empty()) {
            const auto id = ready.front(); ready.pop(); result.push_back(id);
            for (const auto to : edges[id]) if (live[to] && --indegree[to] == 0) ready.push(to);
        }
        if (result.size() != live_count) throw std::invalid_argument("render graph contains a cycle");
        return result;
    }
    void build_lifetimes_and_barriers(CompiledRenderGraph& result) const {
        std::vector<std::optional<std::size_t>> first(resources_.size());
        std::vector<std::size_t> last(resources_.size());
        std::vector<ResourceState> state;
        std::vector<QueueCapability> queue(resources_.size(), QueueCapability::none);
        std::vector<PassId> previous_pass(resources_.size(), invalid_pass);
        for (const auto& resource_value : resources_) state.push_back(resource_value.initial_state);
        for (std::size_t order = 0; order < result.schedule.size(); ++order) {
            const auto pass_id = result.schedule[order];
            for (const auto& use_value : passes_[pass_id].uses) {
                if (!first[use_value.resource]) first[use_value.resource] = order;
                last[use_value.resource] = order;
                const auto previous_queue = queue[use_value.resource];
                const bool queue_change = previous_queue != QueueCapability::none &&
                                          previous_queue != passes_[pass_id].queue;
                if (state[use_value.resource] != use_value.state || queue_change) {
                    result.barriers.push_back({pass_id, previous_pass[use_value.resource],
                                               use_value.resource, state[use_value.resource],
                                               use_value.state, previous_queue, passes_[pass_id].queue,
                                               queue_change});
                }
                state[use_value.resource] = use_value.state;
                queue[use_value.resource] = passes_[pass_id].queue;
                previous_pass[use_value.resource] = pass_id;
            }
        }
        for (VirtualResourceId id = 0; id < resources_.size(); ++id)
            if (first[id]) result.lifetimes.push_back({id, *first[id], last[id], 0});
    }
    void assign_alias_slots(std::vector<Lifetime>& lifetimes) const {
        struct Slot { std::size_t last; std::uint64_t size; ResourceKind kind; };
        std::vector<Slot> slots;
        std::sort(lifetimes.begin(), lifetimes.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        for (auto& lifetime : lifetimes) {
            const auto& resource_value = resources_[lifetime.resource];
            if (resource_value.imported || resource_value.exported) {
                lifetime.alias_slot = static_cast<std::uint32_t>(slots.size());
                slots.push_back({lifetime.last, resource_value.size, resource_value.kind});
                continue;
            }
            auto selected = slots.size();
            for (std::size_t i = 0; i < slots.size(); ++i)
                if (slots[i].last < lifetime.first && slots[i].size >= resource_value.size &&
                    slots[i].kind == resource_value.kind) { selected = i; break; }
            if (selected == slots.size())
                slots.push_back({lifetime.last, resource_value.size, resource_value.kind});
            else slots[selected].last = lifetime.last;
            lifetime.alias_slot = static_cast<std::uint32_t>(selected);
        }
    }

    std::vector<VirtualResource> resources_;
    std::vector<Pass> passes_;
    std::vector<std::vector<PassId>> explicit_edges_;
};

} // namespace graph_engine::render
