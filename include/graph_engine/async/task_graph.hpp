#pragma once

#include "graph_engine/async/runtime.hpp"

#include <exec/async_scope.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <queue>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace graph_engine::async {

using TaskId = std::uint32_t;
enum class SchedulerKind : std::uint8_t { cpu, io };

struct TaskNode {
    std::string name;
    SchedulerKind scheduler;
    std::function<void()> function;
};

class TaskGraph {
public:
    TaskId add(std::string name, SchedulerKind scheduler, std::function<void()> function) {
        if (name.empty() || !function) throw std::invalid_argument("invalid task node");
        nodes_.push_back({std::move(name), scheduler, std::move(function)});
        outgoing_.emplace_back();
        incoming_.emplace_back();
        return static_cast<TaskId>(nodes_.size() - 1);
    }

    void depends_on(TaskId dependent, TaskId prerequisite) {
        check(dependent); check(prerequisite);
        outgoing_[prerequisite].push_back(dependent);
        incoming_[dependent].push_back(prerequisite);
    }

    [[nodiscard]] std::vector<std::vector<TaskId>> levels() const {
        std::vector<std::size_t> indegree(nodes_.size());
        std::vector<TaskId> ready;
        for (TaskId id = 0; id < nodes_.size(); ++id) {
            indegree[id] = incoming_[id].size();
            if (indegree[id] == 0) ready.push_back(id);
        }
        std::vector<std::vector<TaskId>> result;
        std::size_t visited = 0;
        while (!ready.empty()) {
            result.push_back(std::move(ready));
            ready.clear();
            for (const auto id : result.back()) {
                ++visited;
                for (const auto next : outgoing_[id]) if (--indegree[next] == 0) ready.push_back(next);
            }
        }
        if (visited != nodes_.size()) throw std::invalid_argument("task graph contains a cycle");
        return result;
    }

    [[nodiscard]] auto execute(Runtime& runtime) const {
        return stdexec::then(stdexec::just(), [this, &runtime] {
            for (const auto& level : levels()) {
                exec::async_scope scope;
                using CpuSender = decltype(runtime.cpu(std::function<void()>{}));
                using IoSender = decltype(runtime.io(std::function<void()>{}));
                using CpuFuture = decltype(scope.spawn_future(std::declval<CpuSender>()));
                using IoFuture = decltype(scope.spawn_future(std::declval<IoSender>()));
                std::vector<CpuFuture> cpu;
                std::vector<IoFuture> io;
                for (const auto id : level) {
                    auto function = nodes_[id].function;
                    if (nodes_[id].scheduler == SchedulerKind::cpu)
                        cpu.push_back(scope.spawn_future(runtime.cpu(std::move(function))));
                    else
                        io.push_back(scope.spawn_future(runtime.io(std::move(function))));
                }
                for (auto& future : cpu) stdexec::sync_wait(std::move(future)).value();
                for (auto& future : io) stdexec::sync_wait(std::move(future)).value();
                stdexec::sync_wait(scope.on_empty()).value();
            }
        });
    }

private:
    void check(TaskId id) const { if (id >= nodes_.size()) throw std::out_of_range("invalid task id"); }
    std::vector<TaskNode> nodes_;
    std::vector<std::vector<TaskId>> outgoing_;
    std::vector<std::vector<TaskId>> incoming_;
};

} // namespace graph_engine::async
