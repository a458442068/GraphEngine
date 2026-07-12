#pragma once

#include "graph_engine/core/handle.hpp"
#include "graph_engine/core/uuid.hpp"
#include "graph_engine/graph/component_pool.hpp"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace graph_engine {

enum class Relation : std::uint8_t { ownership, reference, dependency, transfer };

struct EdgeData {
    Relation relation = Relation::reference;
    std::uint64_t bandwidth = 0;
    bool synchronized = false;
};

class GraphKernel {
    struct VertexSlot {
        std::uint32_t generation = 1;
        bool alive = false;
        std::string name;
        Uuid uuid;
        VertexHandle owner{};
        std::vector<EdgeHandle> outgoing;
        std::vector<EdgeHandle> incoming;
    };
    struct EdgeSlot {
        std::uint32_t generation = 1;
        bool alive = false;
        VertexHandle source;
        VertexHandle target;
        EdgeData data;
    };

public:
    [[nodiscard]] VertexHandle add_vertex(std::string name, Uuid uuid = Uuid::random(),
                                          VertexHandle owner = {}) {
        validate_name(name);
        if (owner && !valid(owner)) throw std::out_of_range("invalid owner");
        if (uuid.empty() || uuid_index_.contains(uuid)) throw std::invalid_argument("invalid or duplicate UUID");
        const auto candidate_path = child_path(owner, name);
        if (path_index_.contains(candidate_path)) throw std::invalid_argument("duplicate path");

        const auto index = allocate(vertices_, free_vertices_);
        auto& slot = vertices_[index];
        slot.alive = true;
        slot.name = std::move(name);
        slot.uuid = uuid;
        slot.owner = owner;
        slot.outgoing.clear();
        slot.incoming.clear();
        const VertexHandle handle{index, slot.generation};
        uuid_index_.emplace(uuid, handle);
        path_index_.emplace(candidate_path, handle);
        if (owner) add_edge(owner, handle, {.relation = Relation::ownership});
        return handle;
    }

    void remove_vertex(VertexHandle vertex) {
        auto& slot = require(vertex);
        const auto owned = adjacent(vertex, Relation::ownership);
        for (const auto child : owned) remove_vertex(child);
        auto outgoing = slot.outgoing;
        auto incoming = slot.incoming;
        for (const auto edge : outgoing) if (valid(edge)) remove_edge(edge);
        for (const auto edge : incoming) if (valid(edge)) remove_edge(edge);
        for (auto& [_, pool] : components_) pool->erase(vertex);
        uuid_index_.erase(slot.uuid);
        path_index_.erase(path(vertex));
        slot.alive = false;
        slot.name.clear();
        slot.owner = {};
        ++slot.generation;
        free_vertices_.push_back(vertex.index);
    }

    EdgeHandle add_edge(VertexHandle source, VertexHandle target, EdgeData data) {
        require(source);
        require(target);
        if (source == target) throw std::invalid_argument("self edge is not allowed");
        if (data.relation == Relation::ownership && require(target).owner && require(target).owner != source) {
            throw std::invalid_argument("vertex already has another owner");
        }
        for (const auto existing : require(source).outgoing) {
            const auto& edge = require(existing);
            if (edge.target == target && edge.data.relation == data.relation) return existing;
        }
        if ((data.relation == Relation::ownership || data.relation == Relation::dependency) &&
            reachable(target, source, data.relation)) {
            throw std::invalid_argument("relation would introduce a cycle");
        }
        const auto index = allocate(edges_, free_edges_);
        auto& slot = edges_[index];
        slot.alive = true;
        slot.source = source;
        slot.target = target;
        slot.data = data;
        const EdgeHandle handle{index, slot.generation};
        require(source).outgoing.push_back(handle);
        require(target).incoming.push_back(handle);
        if (data.relation == Relation::ownership) require(target).owner = source;
        return handle;
    }

    void remove_edge(EdgeHandle edge) {
        auto& slot = require(edge);
        erase_handle(require(slot.source).outgoing, edge);
        erase_handle(require(slot.target).incoming, edge);
        if (slot.data.relation == Relation::ownership) require(slot.target).owner = {};
        slot.alive = false;
        ++slot.generation;
        free_edges_.push_back(edge.index);
    }

    void rename(VertexHandle vertex, std::string name) {
        validate_name(name);
        auto& slot = require(vertex);
        const auto old_paths = subtree_paths(vertex);
        const auto candidate = child_path(slot.owner, name);
        validate_repath(old_paths, old_paths.front().first, candidate);
        for (const auto& [path_value, _] : old_paths) path_index_.erase(path_value);
        slot.name = std::move(name);
        reindex_subtree(vertex);
    }

    void reparent(VertexHandle vertex, VertexHandle new_owner) {
        auto& slot = require(vertex);
        if (new_owner) require(new_owner);
        if (new_owner == vertex || (new_owner && reachable(vertex, new_owner, Relation::ownership)))
            throw std::invalid_argument("ownership cycle");
        if (slot.owner == new_owner) return;
        const auto old_paths = subtree_paths(vertex);
        const auto candidate = child_path(new_owner, slot.name);
        validate_repath(old_paths, old_paths.front().first, candidate);
        EdgeHandle ownership_edge{};
        for (const auto edge : slot.incoming)
            if (require(edge).data.relation == Relation::ownership) { ownership_edge = edge; break; }
        for (const auto& [path_value, _] : old_paths) path_index_.erase(path_value);
        if (ownership_edge) remove_edge(ownership_edge);
        if (new_owner) add_edge(new_owner, vertex, {.relation = Relation::ownership});
        reindex_subtree(vertex);
    }

    template <meta::ReflectedType T>
    void set_component(VertexHandle vertex, const T& value) {
        require(vertex);
        pool<T>().set(vertex, value);
    }

    template <meta::ReflectedType T>
    [[nodiscard]] T component(VertexHandle vertex) const {
        require(vertex);
        const auto found = components_.find(meta::type_id<T>);
        if (found == components_.end()) throw std::out_of_range("component type not found");
        return static_cast<const ReflectedSoAPool<T>&>(*found->second).get(vertex);
    }

    [[nodiscard]] bool valid(VertexHandle handle) const noexcept {
        return handle.index < vertices_.size() && vertices_[handle.index].alive &&
               vertices_[handle.index].generation == handle.generation;
    }
    [[nodiscard]] bool valid(EdgeHandle handle) const noexcept {
        return handle.index < edges_.size() && edges_[handle.index].alive &&
               edges_[handle.index].generation == handle.generation;
    }
    [[nodiscard]] std::string_view name(VertexHandle vertex) const { return require(vertex).name; }
    [[nodiscard]] Uuid uuid(VertexHandle vertex) const { return require(vertex).uuid; }
    [[nodiscard]] VertexHandle owner(VertexHandle vertex) const { return require(vertex).owner; }
    [[nodiscard]] const EdgeData& edge_data(EdgeHandle edge) const { return require(edge).data; }
    [[nodiscard]] VertexHandle source(EdgeHandle edge) const { return require(edge).source; }
    [[nodiscard]] VertexHandle target(EdgeHandle edge) const { return require(edge).target; }

    [[nodiscard]] std::optional<VertexHandle> find_uuid(const Uuid& uuid) const {
        const auto found = uuid_index_.find(uuid);
        return found == uuid_index_.end() ? std::nullopt : std::optional{found->second};
    }
    [[nodiscard]] std::optional<VertexHandle> find_path(std::string_view path_value) const {
        const auto found = path_index_.find(std::string(path_value));
        return found == path_index_.end() ? std::nullopt : std::optional{found->second};
    }
    [[nodiscard]] std::string path(VertexHandle vertex) const {
        std::vector<std::string_view> parts;
        for (auto current = vertex; current; current = require(current).owner) parts.push_back(require(current).name);
        std::string result;
        for (auto it = parts.rbegin(); it != parts.rend(); ++it) { result += '/'; result += *it; }
        return result;
    }
    [[nodiscard]] std::vector<VertexHandle> vertices() const {
        std::vector<VertexHandle> result;
        for (std::uint32_t i = 0; i < vertices_.size(); ++i)
            if (vertices_[i].alive) result.push_back({i, vertices_[i].generation});
        return result;
    }
    [[nodiscard]] std::vector<EdgeHandle> edges(Relation relation) const {
        std::vector<EdgeHandle> result;
        for (std::uint32_t i = 0; i < edges_.size(); ++i)
            if (edges_[i].alive && edges_[i].data.relation == relation) result.push_back({i, edges_[i].generation});
        return result;
    }
    [[nodiscard]] std::vector<VertexHandle> adjacent(VertexHandle vertex, Relation relation) const {
        std::vector<VertexHandle> result;
        for (const auto edge : require(vertex).outgoing)
            if (require(edge).data.relation == relation) result.push_back(require(edge).target);
        return result;
    }

private:
    template <class Slot>
    static std::uint32_t allocate(std::vector<Slot>& slots, std::vector<std::uint32_t>& free) {
        if (!free.empty()) { const auto index = free.back(); free.pop_back(); return index; }
        slots.emplace_back();
        return static_cast<std::uint32_t>(slots.size() - 1);
    }
    static void erase_handle(std::vector<EdgeHandle>& values, EdgeHandle value) {
        values.erase(std::remove(values.begin(), values.end(), value), values.end());
    }
    static void validate_name(std::string_view name) {
        if (name.empty() || name.contains('/')) throw std::invalid_argument("invalid vertex name");
    }
    VertexSlot& require(VertexHandle handle) {
        if (!valid(handle)) throw std::out_of_range("stale vertex handle");
        return vertices_[handle.index];
    }
    const VertexSlot& require(VertexHandle handle) const {
        if (!valid(handle)) throw std::out_of_range("stale vertex handle");
        return vertices_[handle.index];
    }
    EdgeSlot& require(EdgeHandle handle) {
        if (!valid(handle)) throw std::out_of_range("stale edge handle");
        return edges_[handle.index];
    }
    const EdgeSlot& require(EdgeHandle handle) const {
        if (!valid(handle)) throw std::out_of_range("stale edge handle");
        return edges_[handle.index];
    }
    [[nodiscard]] std::string child_path(VertexHandle owner, std::string_view name) const {
        return owner ? path(owner) + "/" + std::string(name) : "/" + std::string(name);
    }
    [[nodiscard]] bool reachable(VertexHandle from, VertexHandle to, Relation relation) const {
        std::vector<VertexHandle> stack{from};
        std::unordered_map<VertexHandle, bool> visited;
        while (!stack.empty()) {
            const auto current = stack.back(); stack.pop_back();
            if (current == to) return true;
            if (visited.emplace(current, true).second) {
                for (const auto next : adjacent(current, relation)) stack.push_back(next);
            }
        }
        return false;
    }
    [[nodiscard]] std::vector<std::pair<std::string, VertexHandle>> subtree_paths(VertexHandle root) const {
        std::vector<std::pair<std::string, VertexHandle>> result{{path(root), root}};
        for (const auto child : adjacent(root, Relation::ownership)) {
            auto descendants = subtree_paths(child);
            result.insert(result.end(), descendants.begin(), descendants.end());
        }
        return result;
    }
    void reindex_subtree(VertexHandle root) {
        path_index_[path(root)] = root;
        for (const auto child : adjacent(root, Relation::ownership)) reindex_subtree(child);
    }
    void validate_repath(const std::vector<std::pair<std::string, VertexHandle>>& subtree,
                         std::string_view old_root, std::string_view new_root) const {
        std::unordered_map<VertexHandle, bool> members;
        for (const auto& [_, vertex] : subtree) members.emplace(vertex, true);
        for (const auto& [old_path, vertex] : subtree) {
            const auto suffix = std::string_view(old_path).substr(old_root.size());
            const auto candidate = std::string(new_root) + std::string(suffix);
            const auto found = path_index_.find(candidate);
            if (found != path_index_.end() && !members.contains(found->second))
                throw std::invalid_argument("subtree path collision");
            (void)vertex;
        }
    }
    template <meta::ReflectedType T>
    ReflectedSoAPool<T>& pool() {
        auto [it, inserted] = components_.try_emplace(meta::type_id<T>);
        if (inserted) it->second = std::make_unique<ReflectedSoAPool<T>>();
        return static_cast<ReflectedSoAPool<T>&>(*it->second);
    }

    std::vector<VertexSlot> vertices_;
    std::vector<EdgeSlot> edges_;
    std::vector<std::uint32_t> free_vertices_;
    std::vector<std::uint32_t> free_edges_;
    std::unordered_map<Uuid, VertexHandle> uuid_index_;
    std::unordered_map<std::string, VertexHandle> path_index_;
    std::unordered_map<meta::TypeId, std::unique_ptr<ComponentPoolBase>> components_;
};

} // namespace graph_engine
