#include "graph_engine/render/executor_graph.hpp"
#include "graph_engine/render/render_graph.hpp"
#include "graph_engine/render/pbr_pipeline.hpp"
#include "graph_engine/render/physical_resource_plan.hpp"
#include "graph_engine/render/resource_submission.hpp"
#include "graph_engine/render/pbr_execution.hpp"

#include <catch2/catch_test_macros.hpp>

#include <stdexcept>
#include <vector>

namespace {

TEST_CASE("executor graph represents device topology and transfers") {
    using namespace graph_engine;
    using namespace graph_engine::render;
    ExecutorGraph graph;
    const auto adapter = graph.add("Adapter0", {.kind = ExecutorKind::adapter});
    const auto device = graph.add("Device0", {.kind = ExecutorKind::device}, adapter);
    const auto node = graph.add("Node0", {.kind = ExecutorKind::node}, device);
    const auto graphics = graph.add("Graphics", {.kind = ExecutorKind::queue,
                                                   .capability = QueueCapability::graphics,
                                                   .family_index = 0}, node);
    const auto transfer = graph.add("Transfer", {.kind = ExecutorKind::queue,
                                                   .capability = QueueCapability::transfer,
                                                   .family_index = 1}, node);
    graph.connect(transfer, graphics, 16'000'000'000ULL, true);
    REQUIRE(graph.kernel().path(graphics) == "/Adapter0/Device0/Node0/Graphics");
    REQUIRE(graph.kernel().adjacent(transfer, Relation::transfer) == std::vector{graphics});
}

TEST_CASE("render graph compilation schedules live passes and barriers") {
    using namespace graph_engine::render;
    RenderGraph graph;
    const auto depth = graph.resource({"depth", 4'000'000});
    const auto color = graph.resource({"hdr", 8'000'000});
    const auto bloom = graph.resource({"bloom", 2'000'000});
    const auto dead = graph.resource({"unused", 1'000'000});
    const auto output = graph.resource({"swapchain", 8'000'000, true, true,
                                        ResourceState::present});

    const auto shadow = graph.pass("shadow", QueueCapability::graphics);
    const auto forward = graph.pass("forward", QueueCapability::graphics);
    const auto post = graph.pass("post", QueueCapability::compute);
    const auto present = graph.pass("present", QueueCapability::present, true);
    const auto dead_pass = graph.pass("dead", QueueCapability::compute);
    graph.attachment(shadow, depth, ResourceState::depth_attachment);
    graph.read(forward, depth);
    graph.attachment(forward, color, ResourceState::color_attachment);
    graph.read(post, color);
    graph.write(post, bloom, ResourceState::transfer_source);
    graph.read(post, bloom, ResourceState::transfer_source);
    graph.write(post, output, ResourceState::transfer_destination);
    graph.read(present, output, ResourceState::present);
    graph.write(dead_pass, dead, ResourceState::transfer_destination);

    const auto compiled = graph.compile();
    REQUIRE(compiled.schedule == std::vector<PassId>{shadow, forward, post, present});
    REQUIRE(compiled.culled == std::vector<PassId>{dead_pass});
    REQUIRE_FALSE(compiled.barriers.empty());
    bool cross_queue = false;
    for (const auto& barrier : compiled.barriers) {
        cross_queue |= barrier.release_acquire;
        if (barrier.release_acquire) REQUIRE(barrier.source_pass != invalid_pass);
    }
    REQUIRE(cross_queue);
}

TEST_CASE("PBR command plan covers typed passes and split queue barriers") {
    using namespace graph_engine::render;
    const auto pipeline = make_pbr_pipeline(1280, 720);
    const auto compiled = pipeline.graph.compile();
    const auto commands = plan_pbr_commands(pipeline, compiled);
    REQUIRE(commands.size() == 7);
    REQUIRE(commands.front().kind == PbrPassKind::shadow);
    REQUIRE(commands.back().kind == PbrPassKind::present);
    REQUIRE(commands[4].queue == QueueCapability::compute);
    bool release = false;
    bool acquire = false;
    for (const auto& command : commands) {
        release |= !command.barriers_after.empty();
        acquire |= !command.barriers_before.empty() && command.queue != QueueCapability::graphics;
    }
    REQUIRE(release);
    REQUIRE(acquire);
}

TEST_CASE("resource graph records state transition history") {
    using namespace graph_engine::render;
    ResourceGraph graph;
    const auto image = graph.create("Color", {.size = 4096, .imported = true});
    const auto first = graph.transition(image, ResourceState::color_attachment, 0);
    const auto second = graph.transition(image, ResourceState::shader_read, 1);
    REQUIRE(first.timeline_value == 1);
    REQUIRE(second.source_queue == 0);
    REQUIRE(second.target_queue == 1);
    REQUIRE(graph.record(image).version == 2);
    const auto submitted = graph.transition_at(image, ResourceState::transfer_source, 2, 17);
    REQUIRE(submitted.timeline_value == 17);
    REQUIRE_THROWS_AS(graph.transition_at(image, ResourceState::shader_read, 0, 16),
                      std::invalid_argument);
}

TEST_CASE("PBR pipeline compiles all passes in order") {
    using namespace graph_engine::render;
    const auto pipeline = make_pbr_pipeline(1920, 1080);
    const auto compiled = pipeline.graph.compile();
    REQUIRE(compiled.schedule.size() == 7);
    REQUIRE(compiled.culled.empty());
    REQUIRE(pipeline.graph.get_pass(compiled.schedule.front()).name == "Shadow");
    REQUIRE(pipeline.graph.get_pass(compiled.schedule.back()).name == "Present");
    bool compute_to_graphics = false;
    for (const auto& barrier : compiled.barriers) {
        compute_to_graphics |= barrier.source_queue == QueueCapability::compute &&
                               barrier.target_queue == QueueCapability::graphics;
    }
    REQUIRE(compute_to_graphics);
}

TEST_CASE("physical resource plan preserves aliasing and imported resources") {
    using namespace graph_engine::render;
    RenderGraph graph;
    const auto first = graph.resource({"first", 4096});
    const auto second = graph.resource({"second", 2048});
    const auto output = graph.resource({.name = "output", .size = 16384, .imported = true,
        .exported = true, .initial_state = ResourceState::present,
        .kind = ResourceKind::image_2d, .format = PixelFormat::rgba8_srgb,
        .width = 64, .height = 64});
    const auto upload = graph.pass("upload", QueueCapability::transfer);
    const auto consume = graph.pass("consume", QueueCapability::compute);
    const auto recycle = graph.pass("recycle", QueueCapability::compute);
    const auto present = graph.pass("present", QueueCapability::present, true);
    graph.write(upload, first, ResourceState::transfer_destination);
    graph.read(consume, first, ResourceState::shader_read);
    graph.write(recycle, second, ResourceState::transfer_destination);
    graph.read(recycle, second, ResourceState::shader_read);
    graph.write(recycle, output, ResourceState::transfer_destination);
    graph.read(present, output, ResourceState::present);
    graph.depends_on(recycle, consume);

    const auto compiled = graph.compile();
    const auto plan = plan_physical_resources(graph, compiled);
    REQUIRE(plan.allocations.size() == 1);
    REQUIRE(plan.allocations.front().binding_count == 2);
    REQUIRE(plan.allocations.front().declared_size == 4096);
    REQUIRE(plan.bindings.size() == 3);
    REQUIRE(plan.bindings[0].allocation == plan.bindings[1].allocation);
    REQUIRE(plan.bindings[2].allocation == PhysicalResourceBinding::imported_allocation);
    REQUIRE(has_usage(plan.bindings[0].usage, PhysicalUsage::transfer_destination));
    REQUIRE(has_usage(plan.bindings[0].usage, PhysicalUsage::shader_read));
}

TEST_CASE("render submission records final states at the GPU timeline") {
    using namespace graph_engine::render;
    RenderGraph graph;
    const auto buffer = graph.resource({"buffer", 4096, false, true});
    const auto write = graph.pass("write", QueueCapability::transfer);
    const auto consume = graph.pass("consume", QueueCapability::compute, true);
    graph.write(write, buffer, ResourceState::transfer_destination);
    graph.read(consume, buffer, ResourceState::shader_read);
    const auto compiled = graph.compile();
    ResourceGraph resources;
    const auto physical = resources.create("buffer", {.size = 4096});
    const std::vector mapping{physical};
    const auto transitions = record_submission(resources, graph, compiled, mapping,
        [](QueueCapability capability) {
            return capability == QueueCapability::compute ? 3U : 2U;
        }, 42);
    REQUIRE(transitions.size() == 1);
    REQUIRE(transitions[0].after == ResourceState::shader_read);
    REQUIRE(transitions[0].target_queue == 3);
    REQUIRE(transitions[0].timeline_value == 42);
}

} // namespace
