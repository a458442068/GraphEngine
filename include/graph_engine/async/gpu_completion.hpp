#pragma once

#include "graph_engine/async/runtime.hpp"

#include <exec/async_scope.hpp>
#include <stdexec/execution.hpp>

#include <atomic>
#include <cstdint>
#include <stdexcept>
#include <utility>

namespace graph_engine::async {

class GpuStopped : public std::runtime_error {
public:
    GpuStopped() : std::runtime_error("GPU completion service is stopping") {}
};

class GpuCompletionService {
public:
    explicit GpuCompletionService(Runtime& runtime) : runtime_(runtime) {}
    ~GpuCompletionService() { stdexec::sync_wait(scope_.on_empty()); }
    GpuCompletionService(const GpuCompletionService&) = delete;
    GpuCompletionService& operator=(const GpuCompletionService&) = delete;

    template <class Submit, class Wait>
    [[nodiscard]] auto submit(Submit submit, Wait wait) {
        return scope_.spawn_future(runtime_.io(
            [this, submit = std::move(submit), wait = std::move(wait)]() mutable {
                if (!accepting_.load(std::memory_order_acquire)) throw GpuStopped{};
                const std::uint64_t value = submit();
                wait(value);
                return value;
            }));
    }

    void request_stop() noexcept { accepting_.store(false, std::memory_order_release); }
    [[nodiscard]] bool accepting() const noexcept {
        return accepting_.load(std::memory_order_acquire);
    }
    [[nodiscard]] auto on_empty() noexcept { return scope_.on_empty(); }

private:
    Runtime& runtime_;
    exec::async_scope scope_;
    std::atomic_bool accepting_ = true;
};

} // namespace graph_engine::async
