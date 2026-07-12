#pragma once

#include <exec/static_thread_pool.hpp>
#include <stdexec/execution.hpp>

#include <algorithm>
#include <cstddef>
#include <thread>
#include <utility>

namespace graph_engine::async {

class Runtime {
public:
    explicit Runtime(std::size_t cpu_threads = std::thread::hardware_concurrency(),
                     std::size_t io_threads = 2)
        : cpu_(std::max<std::size_t>(1, cpu_threads)),
          io_(std::max<std::size_t>(1, io_threads)) {}

    [[nodiscard]] auto cpu_scheduler() noexcept { return cpu_.get_scheduler(); }
    [[nodiscard]] auto io_scheduler() noexcept { return io_.get_scheduler(); }

    template <class Function>
    [[nodiscard]] auto cpu(Function function) {
        return stdexec::then(stdexec::schedule(cpu_scheduler()), std::move(function));
    }

    template <class Function>
    [[nodiscard]] auto io(Function function) {
        return stdexec::then(stdexec::schedule(io_scheduler()), std::move(function));
    }

private:
    exec::static_thread_pool cpu_;
    exec::static_thread_pool io_;
};

} // namespace graph_engine::async
