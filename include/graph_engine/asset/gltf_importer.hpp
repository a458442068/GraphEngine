#pragma once

#include "graph_engine/asset/asset_graph.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <vector>

#include "graph_engine/asset/image_decoder.hpp"

namespace graph_engine::asset {

struct GltfSummary {
    std::size_t scenes = 0;
    std::size_t nodes = 0;
    std::size_t meshes = 0;
    std::size_t materials = 0;
    std::size_t textures = 0;
    std::size_t images = 0;
};

struct GltfVertex {
    float position[3]{};
    float normal[3]{0.0F, 0.0F, 1.0F};
    float texcoord[2]{};
};

struct GltfPrimitiveData {
    static constexpr std::uint32_t no_material = std::numeric_limits<std::uint32_t>::max();
    std::vector<GltfVertex> vertices;
    std::vector<std::uint32_t> indices;
    std::uint32_t material = no_material;
};

struct GltfSceneData {
    std::vector<GltfPrimitiveData> primitives;
    std::vector<ImageData> images;
};

enum class UploadTarget : std::uint8_t { vertex_buffer, index_buffer, image };

struct UploadCommand {
    UploadTarget target = UploadTarget::vertex_buffer;
    std::uint32_t target_index = 0;
    std::size_t source_offset = 0;
    std::size_t size = 0;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
};

struct UploadBatch {
    std::vector<std::byte> staging;
    std::vector<UploadCommand> commands;
};

class GltfImporter {
public:
    [[nodiscard]] GltfSummary inspect(const std::filesystem::path& path) const;
    [[nodiscard]] GltfSceneData load_scene(const std::filesystem::path& path) const;
    [[nodiscard]] UploadBatch make_upload_batch(const GltfSceneData& scene) const;
    [[nodiscard]] VertexHandle import(const std::filesystem::path& path, AssetGraph& graph,
                                      VertexHandle owner = {}) const;
};

} // namespace graph_engine::asset
