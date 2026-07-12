#include "graph_engine/asset/gltf_importer.hpp"

#include <fastgltf/core.hpp>

#include <stdexcept>
#include <string>

namespace graph_engine::asset {
namespace {

fastgltf::Asset load(const std::filesystem::path& path) {
    fastgltf::GltfFileStream file(path);
    if (!file.isOpen()) throw std::runtime_error("open glTF: " + path.string());
    fastgltf::Parser parser;
    constexpr auto options = fastgltf::Options::DontRequireValidAssetMember |
                             fastgltf::Options::LoadExternalBuffers |
                             fastgltf::Options::LoadExternalImages |
                             fastgltf::Options::GenerateMeshIndices;
    auto result = parser.loadGltf(file, path.parent_path(), options);
    if (result.error() != fastgltf::Error::None)
        throw std::runtime_error("parse glTF: " + std::string(fastgltf::getErrorMessage(result.error())));
    return std::move(result.get());
}

} // namespace


GltfSummary GltfImporter::inspect(const std::filesystem::path& path) const {
    const auto asset = load(path);
    return {asset.scenes.size(), asset.nodes.size(), asset.meshes.size(), asset.materials.size(),
            asset.textures.size(), asset.images.size()};
}

VertexHandle GltfImporter::import(const std::filesystem::path& path, AssetGraph& graph,
                                  VertexHandle owner) const {
    const auto asset = load(path);
    const auto scene = graph.add(path.stem().string(), {AssetKind::scene, path.string(), 0}, owner);
    for (std::size_t i = 0; i < asset.meshes.size(); ++i)
        graph.add(asset.meshes[i].name.empty() ? "Mesh" + std::to_string(i) : std::string(asset.meshes[i].name),
                  {AssetKind::mesh, path.string(), 0}, scene);
    for (std::size_t i = 0; i < asset.materials.size(); ++i)
        graph.add(asset.materials[i].name.empty() ? "Material" + std::to_string(i)
                                                  : std::string(asset.materials[i].name),
                  {AssetKind::material, path.string(), 0}, scene);
    for (std::size_t i = 0; i < asset.images.size(); ++i)
        graph.add(asset.images[i].name.empty() ? "Texture" + std::to_string(i)
                                               : std::string(asset.images[i].name),
                  {AssetKind::texture, path.string(), 0}, scene);
    return scene;
}

} // namespace graph_engine::asset
