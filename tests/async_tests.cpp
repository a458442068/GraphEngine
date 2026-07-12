#include "graph_engine/async/task_graph.hpp"

#include <stdexec/execution.hpp>
#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <stdexcept>
#include <thread>

namespace {

TEST_CASE("runtime schedules CPU senders") {
    graph_engine::async::Runtime runtime(2, 1);
    auto sender = runtime.cpu([] { return 42; });
    auto [value] = stdexec::sync_wait(std::move(sender)).value();
    REQUIRE(value == 42);
}

TEST_CASE("task graph waits for dynamic dependencies") {
    using namespace graph_engine::async;
    Runtime runtime(4, 1);
    TaskGraph graph;
    std::atomic<int> state = 0;
    const auto a = graph.add("A", SchedulerKind::cpu, [&] { state.fetch_add(1); });
    const auto b = graph.add("B", SchedulerKind::io, [&] { state.fetch_add(2); });
    const auto c = graph.add("C", SchedulerKind::cpu, [&] {
        REQUIRE(state.load() == 3);
        state.fetch_add(4);
    });
    graph.depends_on(c, a);
    graph.depends_on(c, b);
    stdexec::sync_wait(graph.execute(runtime)).value();
    REQUIRE(state.load() == 7);
}

TEST_CASE("task graph propagates task errors") {
    using namespace graph_engine::async;
    Runtime runtime(2, 1);
    TaskGraph graph;
    graph.add("failure", SchedulerKind::cpu, [] { throw std::runtime_error("expected"); });
    REQUIRE_THROWS_AS(stdexec::sync_wait(graph.execute(runtime)).value(), std::runtime_error);
}

} // namespace
