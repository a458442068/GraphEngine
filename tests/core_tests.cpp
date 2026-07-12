#include "graph_engine/graph/kernel.hpp"
#include "graph_engine/graph/bgl.hpp"
#include "graph_engine/meta/binary.hpp"

#include <boost/graph/topological_sort.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

struct Transform {
    static constexpr std::string_view persistent_name = "graph_engine.Transform";
    static constexpr std::uint32_t schema_version = 1;
    float x{};
    float y{};
    std::string label;
};

struct SceneData {
    static constexpr std::string_view persistent_name = "graph_engine.SceneData";
    static constexpr std::uint32_t schema_version = 3;
    std::string name;
    std::vector<std::uint32_t> mesh_ids;
};

TEST_CASE("reflection metadata and binary serialization round trip") {
    static_assert(graph_engine::meta::fields<Transform>().size() == 3);
    static_assert(graph_engine::meta::type_id<Transform> ==
                  graph_engine::meta::fnv1a("graph_engine.Transform"));
    const SceneData input{"Sponza", {2, 3, 5, 7}};
    const auto bytes = graph_engine::meta::serialize(input);
    const auto output = graph_engine::meta::deserialize<SceneData>(bytes);
    REQUIRE(output.name == input.name);
    REQUIRE(output.mesh_ids == input.mesh_ids);
}

TEST_CASE("graph handles remain stable across hierarchy changes") {
    using namespace graph_engine;
    GraphKernel graph;
    const auto root = graph.add_vertex("Assets");
    const auto model = graph.add_vertex("Model", Uuid::random(), root);
    const auto material = graph.add_vertex("Material");
    graph.add_edge(model, material, {.relation = Relation::reference});
    graph.add_edge(root, material, {.relation = Relation::dependency});
    REQUIRE(graph.path(model) == "/Assets/Model");
    REQUIRE(graph.adjacent(model, Relation::reference) == std::vector{material});

    graph.rename(root, "Content");
    REQUIRE(graph.path(model) == "/Content/Model");
    REQUIRE(graph.find_path("/Assets/Model") == std::nullopt);
    REQUIRE(graph.find_path("/Content/Model") == model);

    const auto destination = graph.add_vertex("Destination");
    graph.reparent(model, destination);
    REQUIRE(graph.path(model) == "/Destination/Model");

    const auto stale = material;
    graph.remove_vertex(material);
    REQUIRE_FALSE(graph.valid(stale));
    const auto replacement = graph.add_vertex("Replacement");
    REQUIRE(replacement.index == stale.index);
    REQUIRE(replacement.generation != stale.generation);
}

TEST_CASE("reflected SoA components survive dense removal") {
    using namespace graph_engine;
    GraphKernel graph;
    const auto a = graph.add_vertex("A");
    const auto b = graph.add_vertex("B");
    graph.set_component(a, Transform{1.0F, 2.0F, "first"});
    graph.set_component(b, Transform{3.0F, 4.0F, "second"});
    REQUIRE(graph.component<Transform>(a).label == "first");
    graph.remove_vertex(a);
    REQUIRE(graph.component<Transform>(b).x == 3.0F);
}

TEST_CASE("dependency relation rejects cycles") {
    using namespace graph_engine;
    GraphKernel graph;
    const auto a = graph.add_vertex("A");
    const auto b = graph.add_vertex("B");
    const auto c = graph.add_vertex("C");
    graph.add_edge(a, b, {.relation = Relation::dependency});
    graph.add_edge(b, c, {.relation = Relation::dependency});
    REQUIRE_THROWS_AS(graph.add_edge(c, a, {.relation = Relation::dependency}),
                      std::invalid_argument);
}

TEST_CASE("Boost.Graph adapter supports topological sorting") {
    using namespace graph_engine;
    GraphKernel graph;
    const auto a = graph.add_vertex("A");
    const auto b = graph.add_vertex("B");
    const auto c = graph.add_vertex("C");
    graph.add_edge(a, b, {.relation = Relation::dependency});
    graph.add_edge(b, c, {.relation = Relation::dependency});
    RelationView dependencies(graph, Relation::dependency);
    std::vector<VertexHandle> reverse;
    boost::topological_sort(dependencies, std::back_inserter(reverse));
    REQUIRE(reverse == std::vector<VertexHandle>{c, b, a});
}

} // namespace
