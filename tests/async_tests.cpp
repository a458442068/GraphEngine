#include "graph_engine/async/task_graph.hpp"
#include "graph_engine/async/gpu_completion.hpp"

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

TEST_CASE("GPU completion stop rejects new work and drains submitted work") {
    using namespace graph_engine::async;
    Runtime runtime(2, 2);
    GpuCompletionService service(runtime);
    std::atomic_bool submitted = false;
    std::atomic_int backend_calls = 0;
    auto first = service.submit([&] {
        submitted.store(true, std::memory_order_release);
        ++backend_calls;
        return std::uint64_t{7};
    }, [](std::uint64_t) { std::this_thread::sleep_for(std::chrono::milliseconds(10)); });
    while (!submitted.load(std::memory_order_acquire)) std::this_thread::yield();
    service.request_stop();
    auto rejected = service.submit([&] {
        ++backend_calls;
        return std::uint64_t{8};
    }, [](std::uint64_t) {});
    const auto [value] = stdexec::sync_wait(std::move(first)).value();
    REQUIRE(value == 7);
    REQUIRE_THROWS_AS(stdexec::sync_wait(std::move(rejected)).value(), GpuStopped);
    stdexec::sync_wait(service.on_empty()).value();
    REQUIRE(backend_calls.load() == 1);
}

} // namespace
