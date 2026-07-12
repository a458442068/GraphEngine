#include "graph_engine/asset/hot_reload.hpp"

#include <algorithm>
#include <queue>
#include <stdexcept>
#include <unordered_set>

namespace graph_engine::asset {

FileWatcher::Snapshot FileWatcher::snapshot(const std::filesystem::path& path) {
    std::error_code error;
    const bool exists = std::filesystem::exists(path, error);
    if (error) throw std::filesystem::filesystem_error("inspect watched file", path, error);
    if (!exists) return {};
    const auto write_time = std::filesystem::last_write_time(path, error);
    if (error) throw std::filesystem::filesystem_error("read watched file time", path, error);
    const auto size = std::filesystem::is_regular_file(path, error)
        ? std::filesystem::file_size(path, error) : 0;
    if (error) throw std::filesystem::filesystem_error("read watched file size", path, error);
    return {true, write_time, size};
}

void FileWatcher::watch(std::filesystem::path path) {
    if (path.empty()) throw std::invalid_argument("watched path cannot be empty");
    path = std::filesystem::absolute(std::move(path)).lexically_normal();
    files_.insert_or_assign(path, snapshot(path));
}

std::vector<FileEvent> FileWatcher::poll() {
    std::vector<FileEvent> result;
    for (auto& [path, previous] : files_) {
        const auto current = snapshot(path);
        if (current.exists != previous.exists)
            result.push_back({path, current.exists ? FileChange::created : FileChange::removed});
        else if (current.exists &&
                 (current.write_time != previous.write_time || current.size != previous.size))
            result.push_back({path, FileChange::modified});
        previous = current;
    }
    std::ranges::sort(result, {}, [](const auto& event) { return event.path.string(); });
    return result;
}

std::vector<VertexHandle> affected_cook_assets(const AssetGraph& graph,
                                                const std::vector<VertexHandle>& changed) {
    std::vector<VertexHandle> result;
    std::queue<VertexHandle> pending;
    std::unordered_set<VertexHandle> visited;
    for (const auto asset : changed) {
        if (!graph.graph().valid(asset)) throw std::out_of_range("changed asset is stale");
        if (visited.insert(asset).second) pending.push(asset);
    }
    while (!pending.empty()) {
        const auto asset = pending.front();
        pending.pop();
        result.push_back(asset);
        for (const auto dependent : graph.graph().adjacent(asset, Relation::dependency))
            if (visited.insert(dependent).second) pending.push(dependent);
    }
    return result;
}

} // namespace graph_engine::asset
