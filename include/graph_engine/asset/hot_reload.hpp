#pragma once

#include "graph_engine/asset/asset_graph.hpp"
#include "graph_engine/async/runtime.hpp"

#include <cstdint>
#include <filesystem>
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

} // namespace graph_engine::asset
