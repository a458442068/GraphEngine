#pragma once

#include "graph_engine/asset/asset_graph.hpp"

#include <cstddef>
#include <filesystem>

namespace graph_engine::asset {

struct GltfSummary {
    std::size_t scenes = 0;
    std::size_t nodes = 0;
    std::size_t meshes = 0;
    std::size_t materials = 0;
    std::size_t textures = 0;
    std::size_t images = 0;
};

class GltfImporter {
public:
    [[nodiscard]] GltfSummary inspect(const std::filesystem::path& path) const;
    [[nodiscard]] VertexHandle import(const std::filesystem::path& path, AssetGraph& graph,
                                      VertexHandle owner = {}) const;
};

} // namespace graph_engine::asset
