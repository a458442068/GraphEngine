#pragma once

#include "graph_engine/asset/asset_graph.hpp"
#include "graph_engine/async/runtime.hpp"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <unordered_map>
#include <vector>

namespace graph_engine::asset {

enum class FileChange : std::uint8_t { created, modified, removed };

struct FileEvent {
    std::filesystem::path path;
    FileChange change = FileChange::modified;
};

class FileWatcher {
public:
    void watch(std::filesystem::path path);
    [[nodiscard]] std::vector<FileEvent> poll();
    [[nodiscard]] auto poll(async::Runtime& runtime) {
        return runtime.io([this] { return poll(); });
    }

private:
    struct Snapshot {
        bool exists = false;
        std::filesystem::file_time_type write_time{};
        std::uintmax_t size = 0;
    };
    [[nodiscard]] static Snapshot snapshot(const std::filesystem::path& path);
    std::unordered_map<std::filesystem::path, Snapshot> files_;
};

[[nodiscard]] std::vector<VertexHandle> affected_cook_assets(
    const AssetGraph& graph, const std::vector<VertexHandle>& changed);

struct ReloadHandlers {
    std::function<void(VertexHandle, FileChange)> cook;
    std::function<void(VertexHandle, FileChange)> shader;
    std::function<void(VertexHandle, FileChange)> graph;
};

struct ReloadReport {
    std::size_t events = 0;
    std::size_t affected = 0;
    std::size_t cooked = 0;
    std::size_t shader_reloads = 0;
    std::size_t graph_reloads = 0;
};

class HotReloadCoordinator {
public:
    void watch(VertexHandle asset, std::filesystem::path path);
    [[nodiscard]] auto reload(async::Runtime& runtime, const AssetGraph& graph,
                              ReloadHandlers handlers) {
        auto events = watcher_.poll(runtime);
        return stdexec::then(stdexec::continues_on(std::move(events), runtime.cpu_scheduler()),
            [this, &graph, handlers = std::move(handlers)](std::vector<FileEvent> changes) mutable {
                return execute(graph, changes, handlers);
            });
    }

private:
    [[nodiscard]] ReloadReport execute(const AssetGraph& graph,
                                       const std::vector<FileEvent>& events,
                                       const ReloadHandlers& handlers) const;
    FileWatcher watcher_;
    std::unordered_map<std::filesystem::path, VertexHandle> assets_;
};

} // namespace graph_engine::asset
