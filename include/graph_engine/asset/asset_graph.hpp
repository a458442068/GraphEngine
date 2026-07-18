#pragma once

#include "graph_engine/graph/kernel.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace graph_engine::asset {

enum class AssetKind : std::uint8_t {
    directory, scene, prefab, mesh, material, texture, shader_module, shader_graph,
    root_signature_graph, render_dependency_graph, render_queue_graph, pipeline
};

struct AssetRecord {
    static constexpr std::string_view persistent_name = "graph_engine.asset.AssetRecord";
    static constexpr std::uint32_t schema_version = 1;
    AssetKind kind = AssetKind::directory;
    std::string source_path;
    std::uint64_t source_hash = 0;
};

struct SoftReference {
    VertexHandle source;
    std::string target_path;
};

class AssetGraph {
public:
    VertexHandle add(std::string name, AssetRecord asset, VertexHandle owner = {},
                     Uuid uuid = Uuid::random()) {
        const auto vertex = graph_.add_vertex(std::move(name), uuid, owner);
        graph_.set_component(vertex, asset);
        return vertex;
    }
    EdgeHandle hard_link(VertexHandle source, VertexHandle target) {
        return graph_.add_edge(source, target, {.relation = Relation::reference});
    }
    EdgeHandle cook_dependency(VertexHandle dependent, VertexHandle prerequisite) {
        return graph_.add_edge(prerequisite, dependent, {.relation = Relation::dependency});
    }
    void soft_link(VertexHandle source, std::string target_path) {
        if (!graph_.valid(source) || target_path.empty() || target_path.front() != '/')
            throw std::invalid_argument("invalid soft reference");
        soft_.push_back({source, std::move(target_path)});
    }
    [[nodiscard]] std::optional<VertexHandle> resolve(const SoftReference& reference) const {
        return graph_.find_path(reference.target_path);
    }
    [[nodiscard]] const std::vector<SoftReference>& soft_references() const noexcept { return soft_; }
    [[nodiscard]] GraphKernel& graph() noexcept { return graph_; }
    [[nodiscard]] const GraphKernel& graph() const noexcept { return graph_; }
private:
    GraphKernel graph_;
    std::vector<SoftReference> soft_;
};

enum class Residency : std::uint8_t { cpu, device, node, service };

struct ContentRecord {
    static constexpr std::string_view persistent_name = "graph_engine.asset.ContentRecord";
    static constexpr std::uint32_t schema_version = 1;
    AssetKind source_kind = AssetKind::directory;
    Residency residency = Residency::cpu;
    VertexHandle executor{};
    std::uint64_t package_offset = 0;
    std::uint64_t package_size = 0;
};

class ContentGraph {
public:
    VertexHandle add(std::string name, ContentRecord content, VertexHandle owner = {},
                     Uuid uuid = Uuid::random()) {
        if (content.residency == Residency::cpu && content.executor)
            throw std::invalid_argument("CPU content cannot have executor residency");
        if (content.residency != Residency::cpu && !content.executor)
            throw std::invalid_argument("device content requires executor residency");
        const auto vertex = graph_.add_vertex(std::move(name), uuid, owner);
        graph_.set_component(vertex, content);
        return vertex;
    }
    EdgeHandle hard_link(VertexHandle source, VertexHandle target) {
        return graph_.add_edge(source, target, {.relation = Relation::reference});
    }
    [[nodiscard]] GraphKernel& graph() noexcept { return graph_; }
    [[nodiscard]] const GraphKernel& graph() const noexcept { return graph_; }
private:
    GraphKernel graph_;
};

} // namespace graph_engine::asset
