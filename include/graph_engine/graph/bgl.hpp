#pragma once

#include "graph_engine/graph/kernel.hpp"

#include <boost/graph/graph_traits.hpp>
#include <boost/graph/properties.hpp>
#include <boost/property_map/property_map.hpp>

#include <cstddef>
#include <unordered_map>
#include <utility>
#include <vector>

namespace graph_engine {

class RelationView {
public:
    using VertexIterator = std::vector<VertexHandle>::const_iterator;
    using EdgeIterator = std::vector<EdgeHandle>::const_iterator;

    RelationView(const GraphKernel& kernel, Relation relation) : kernel_(&kernel), relation_(relation) {
        vertices_ = kernel.vertices();
        edges_ = kernel.edges(relation);
        for (std::size_t i = 0; i < vertices_.size(); ++i) {
            index_.emplace(vertices_[i], i);
            outgoing_.try_emplace(vertices_[i]);
            incoming_.try_emplace(vertices_[i]);
            adjacent_.try_emplace(vertices_[i]);
        }
        for (const auto edge : edges_) {
            outgoing_[kernel.source(edge)].push_back(edge);
            incoming_[kernel.target(edge)].push_back(edge);
            adjacent_[kernel.source(edge)].push_back(kernel.target(edge));
        }
    }

    [[nodiscard]] const GraphKernel& kernel() const noexcept { return *kernel_; }
    [[nodiscard]] const std::vector<VertexHandle>& vertex_list() const noexcept { return vertices_; }
    [[nodiscard]] const std::vector<EdgeHandle>& edge_list() const noexcept { return edges_; }
    [[nodiscard]] const std::vector<EdgeHandle>& outgoing(VertexHandle vertex) const { return outgoing_.at(vertex); }
    [[nodiscard]] const std::vector<EdgeHandle>& incoming(VertexHandle vertex) const { return incoming_.at(vertex); }
    [[nodiscard]] const std::vector<VertexHandle>& adjacent(VertexHandle vertex) const { return adjacent_.at(vertex); }
    [[nodiscard]] std::size_t index(VertexHandle vertex) const { return index_.at(vertex); }

private:
    const GraphKernel* kernel_;
    Relation relation_;
    std::vector<VertexHandle> vertices_;
    std::vector<EdgeHandle> edges_;
    std::unordered_map<VertexHandle, std::vector<EdgeHandle>> outgoing_;
    std::unordered_map<VertexHandle, std::vector<EdgeHandle>> incoming_;
    std::unordered_map<VertexHandle, std::vector<VertexHandle>> adjacent_;
    std::unordered_map<VertexHandle, std::size_t> index_;
};

struct VertexIndexMap {
    using key_type = VertexHandle;
    using value_type = std::size_t;
    using reference = std::size_t;
    using category = boost::readable_property_map_tag;
    const RelationView* graph{};
};

inline std::size_t get(VertexIndexMap map, VertexHandle vertex) { return map.graph->index(vertex); }

inline auto vertices(const RelationView& graph) {
    return std::pair{graph.vertex_list().begin(), graph.vertex_list().end()};
}
inline auto edges(const RelationView& graph) {
    return std::pair{graph.edge_list().begin(), graph.edge_list().end()};
}
inline auto out_edges(VertexHandle vertex, const RelationView& graph) {
    const auto& values = graph.outgoing(vertex);
    return std::pair{values.begin(), values.end()};
}
inline auto in_edges(VertexHandle vertex, const RelationView& graph) {
    const auto& values = graph.incoming(vertex);
    return std::pair{values.begin(), values.end()};
}
inline auto adjacent_vertices(VertexHandle vertex, const RelationView& graph) {
    const auto& values = graph.adjacent(vertex);
    return std::pair{values.begin(), values.end()};
}
inline VertexHandle source(EdgeHandle edge, const RelationView& graph) { return graph.kernel().source(edge); }
inline VertexHandle target(EdgeHandle edge, const RelationView& graph) { return graph.kernel().target(edge); }
inline std::size_t num_vertices(const RelationView& graph) { return graph.vertex_list().size(); }
inline std::size_t num_edges(const RelationView& graph) { return graph.edge_list().size(); }
inline std::size_t out_degree(VertexHandle vertex, const RelationView& graph) { return graph.outgoing(vertex).size(); }
inline std::size_t in_degree(VertexHandle vertex, const RelationView& graph) { return graph.incoming(vertex).size(); }
inline VertexHandle vertex(std::size_t index, const RelationView& graph) { return graph.vertex_list().at(index); }
inline VertexIndexMap get(boost::vertex_index_t, const RelationView& graph) { return {&graph}; }

} // namespace graph_engine

namespace boost {

template <>
struct graph_traits<graph_engine::RelationView> {
    using vertex_descriptor = graph_engine::VertexHandle;
    using edge_descriptor = graph_engine::EdgeHandle;
    using directed_category = directed_tag;
    using edge_parallel_category = disallow_parallel_edge_tag;
    struct traversal_category : bidirectional_graph_tag, adjacency_graph_tag,
                                vertex_list_graph_tag, edge_list_graph_tag {};
    using vertices_size_type = std::size_t;
    using edges_size_type = std::size_t;
    using degree_size_type = std::size_t;
    using vertex_iterator = graph_engine::RelationView::VertexIterator;
    using edge_iterator = graph_engine::RelationView::EdgeIterator;
    using out_edge_iterator = graph_engine::RelationView::EdgeIterator;
    using in_edge_iterator = graph_engine::RelationView::EdgeIterator;
    using adjacency_iterator = graph_engine::RelationView::VertexIterator;
    static vertex_descriptor null_vertex() { return {}; }
};

template <>
struct property_map<graph_engine::RelationView, vertex_index_t> {
    using type = graph_engine::VertexIndexMap;
    using const_type = graph_engine::VertexIndexMap;
};

} // namespace boost
