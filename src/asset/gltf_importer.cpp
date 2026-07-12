#include "graph_engine/asset/gltf_importer.hpp"

#include <fastgltf/core.hpp>
#include <fastgltf/tools.hpp>

#include <algorithm>
#include <cstring>
#include <span>
#include <stdexcept>
#include <string>
#include <type_traits>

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

std::span<const std::byte> source_bytes(const fastgltf::Asset& asset,
                                        const fastgltf::DataSource& source) {
    return std::visit(fastgltf::visitor{
        [](const fastgltf::sources::Array& value) -> std::span<const std::byte> {
            return {value.bytes.data(), value.bytes.size()};
        },
        [](const fastgltf::sources::Vector& value) -> std::span<const std::byte> {
            return value.bytes;
        },
        [](const fastgltf::sources::ByteView& value) -> std::span<const std::byte> {
            return value.bytes;
        },
        [&asset](const fastgltf::sources::BufferView& value) -> std::span<const std::byte> {
            const auto& view = asset.bufferViews.at(value.bufferViewIndex);
            const auto bytes = source_bytes(asset, asset.buffers.at(view.bufferIndex).data);
            if (view.byteOffset + view.byteLength > bytes.size())
                throw std::runtime_error("glTF image buffer view is out of bounds");
            return bytes.subspan(view.byteOffset, view.byteLength);
        },
        [](const auto&) -> std::span<const std::byte> {
            throw std::runtime_error("glTF source was not loaded into memory");
        }
    }, source);
}

const fastgltf::Accessor& attribute(const fastgltf::Asset& asset,
                                    const fastgltf::Primitive& primitive,
                                    std::string_view name) {
    const auto position = primitive.findAttribute(name);
    if (position == primitive.attributes.end())
        throw std::runtime_error("glTF primitive is missing " + std::string(name));
    return asset.accessors.at(position->accessorIndex);
}

void require_accessor(const fastgltf::Accessor& accessor, fastgltf::AccessorType type,
                      std::size_t count, std::string_view semantic) {
    if (accessor.type != type || accessor.count != count)
        throw std::runtime_error("invalid glTF " + std::string(semantic) + " accessor");
}

std::size_t append_aligned(std::vector<std::byte>& destination, const void* data,
                           std::size_t size) {
    constexpr std::size_t alignment = 16;
    const auto offset = (destination.size() + alignment - 1) & ~(alignment - 1);
    destination.resize(offset + size);
    if (size != 0) std::memcpy(destination.data() + offset, data, size);
    return offset;
}

} // namespace


GltfSummary GltfImporter::inspect(const std::filesystem::path& path) const {
    const auto asset = load(path);
    return {asset.scenes.size(), asset.nodes.size(), asset.meshes.size(), asset.materials.size(),
            asset.textures.size(), asset.images.size()};
}

GltfSceneData GltfImporter::load_scene(const std::filesystem::path& path) const {
    const auto asset = load(path);
    GltfSceneData result;
    for (const auto& mesh : asset.meshes) {
        for (const auto& primitive : mesh.primitives) {
            if (primitive.type != fastgltf::PrimitiveType::Triangles)
                throw std::runtime_error("only triangle glTF primitives are supported");
            GltfPrimitiveData output;
            const auto& positions = attribute(asset, primitive, "POSITION");
            require_accessor(positions, fastgltf::AccessorType::Vec3, positions.count, "POSITION");
            output.vertices.resize(positions.count);
            fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec3>(asset, positions,
                [&output](const auto& value, std::size_t index) {
                    output.vertices[index].position[0] = value[0];
                    output.vertices[index].position[1] = value[1];
                    output.vertices[index].position[2] = value[2];
                });

            const auto normals = primitive.findAttribute("NORMAL");
            if (normals != primitive.attributes.end()) {
                const auto& accessor = asset.accessors.at(normals->accessorIndex);
                require_accessor(accessor, fastgltf::AccessorType::Vec3, output.vertices.size(), "NORMAL");
                fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec3>(asset, accessor,
                    [&output](const auto& value, std::size_t index) {
                        output.vertices[index].normal[0] = value[0];
                        output.vertices[index].normal[1] = value[1];
                        output.vertices[index].normal[2] = value[2];
                    });
            }
            const auto texcoords = primitive.findAttribute("TEXCOORD_0");
            if (texcoords != primitive.attributes.end()) {
                const auto& accessor = asset.accessors.at(texcoords->accessorIndex);
                require_accessor(accessor, fastgltf::AccessorType::Vec2, output.vertices.size(), "TEXCOORD_0");
                fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec2>(asset, accessor,
                    [&output](const auto& value, std::size_t index) {
                        output.vertices[index].texcoord[0] = value[0];
                        output.vertices[index].texcoord[1] = value[1];
                    });
            }
            if (primitive.indicesAccessor) {
                const auto& indices = asset.accessors.at(*primitive.indicesAccessor);
                if (indices.type != fastgltf::AccessorType::Scalar)
                    throw std::runtime_error("invalid glTF index accessor");
                output.indices.reserve(indices.count);
                fastgltf::iterateAccessor<std::uint32_t>(asset, indices,
                    [&output](std::uint32_t value) { output.indices.push_back(value); });
            } else {
                output.indices.resize(output.vertices.size());
                for (std::uint32_t index = 0; index < output.indices.size(); ++index)
                    output.indices[index] = index;
            }
            if (primitive.materialIndex)
                output.material = static_cast<std::uint32_t>(*primitive.materialIndex);
            result.primitives.push_back(std::move(output));
        }
    }
    for (const auto& image : asset.images) result.images.push_back(decode_image(source_bytes(asset, image.data)));
    return result;
}

UploadBatch GltfImporter::make_upload_batch(const GltfSceneData& scene) const {
    UploadBatch result;
    for (std::uint32_t index = 0; index < scene.primitives.size(); ++index) {
        const auto& primitive = scene.primitives[index];
        const auto vertex_size = primitive.vertices.size() * sizeof(GltfVertex);
        const auto vertex_offset = append_aligned(result.staging, primitive.vertices.data(), vertex_size);
        result.commands.push_back({UploadTarget::vertex_buffer, index, vertex_offset, vertex_size});
        const auto index_size = primitive.indices.size() * sizeof(std::uint32_t);
        const auto index_offset = append_aligned(result.staging, primitive.indices.data(), index_size);
        result.commands.push_back({UploadTarget::index_buffer, index, index_offset, index_size});
    }
    for (std::uint32_t index = 0; index < scene.images.size(); ++index) {
        const auto& image = scene.images[index];
        const auto offset = append_aligned(result.staging, image.rgba.data(), image.rgba.size());
        result.commands.push_back({UploadTarget::image, index, offset, image.rgba.size(),
            static_cast<std::uint32_t>(image.width), static_cast<std::uint32_t>(image.height)});
    }
    return result;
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
