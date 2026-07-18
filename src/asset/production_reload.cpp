#include "graph_engine/asset/production_reload.hpp"

#include "graph_engine/meta/schema.hpp"

#include <fstream>
#include <span>
#include <stdexcept>
#include <string_view>

namespace graph_engine::asset {
namespace {

std::vector<std::byte> read_file(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input) throw std::runtime_error("cannot open source file: " + path.string());
    const auto end = input.tellg();
    if (end < 0) throw std::runtime_error("cannot determine source size: " + path.string());
    std::vector<std::byte> result(static_cast<std::size_t>(end));
    input.seekg(0);
    if (!result.empty()) {
        input.read(reinterpret_cast<char*>(result.data()), static_cast<std::streamsize>(result.size()));
        if (!input) throw std::runtime_error("cannot read source file: " + path.string());
    }
    return result;
}

std::uint64_t source_hash(std::span<const std::byte> source) {
    std::uint64_t hash = 1469598103934665603ULL;
    for (const auto value : source) {
        hash ^= std::to_integer<unsigned char>(value);
        hash *= 1099511628211ULL;
    }
    return hash;
}

bool graph_asset(AssetKind kind) {
    return kind == AssetKind::shader_graph || kind == AssetKind::root_signature_graph ||
           kind == AssetKind::render_dependency_graph || kind == AssetKind::render_queue_graph ||
           kind == AssetKind::pipeline;
}

const char* stage_name(ReloadStage stage) {
    switch (stage) {
    case ReloadStage::cook: return "Cook";
    case ReloadStage::shader: return "Shader";
    case ReloadStage::graph: return "Graph";
    }
    return "Reload";
}

std::string asset_label(const AssetGraph& graph, VertexHandle asset) {
    if (!graph.graph().valid(asset)) return "<stale asset>";
    const auto record = graph.graph().component<AssetRecord>(asset);
    return record.source_path.empty() ? std::string(graph.graph().name(asset)) : record.source_path;
}

} // namespace

ProductionReloadService::ProductionReloadService(const AssetGraph& graph,
                                                 std::filesystem::path source_root)
    : graph_(graph), source_root_(source_root.empty() ? std::filesystem::current_path()
                                                       : std::filesystem::absolute(source_root)) {}

ReloadHandlers ProductionReloadService::handlers() {
    return {
        [this](VertexHandle asset, FileChange change) { cook_asset(asset, change); },
        [this](VertexHandle asset, FileChange change) { compile_shader(asset, change); },
        [this](VertexHandle asset, FileChange change) { compile_graph(asset, change); }};
}

std::shared_ptr<const CookedArtifact> ProductionReloadService::cooked(VertexHandle asset) const {
    std::scoped_lock lock(mutex_);
    const auto found = cooked_.find(asset);
    return found == cooked_.end() ? nullptr : found->second;
}

std::shared_ptr<const ShaderArtifact> ProductionReloadService::shader(VertexHandle asset) const {
    std::scoped_lock lock(mutex_);
    const auto found = shaders_.find(asset);
    return found == shaders_.end() ? nullptr : found->second;
}

ShaderReloadSnapshot ProductionReloadService::shader_snapshot(VertexHandle asset) const {
    std::scoped_lock lock(mutex_);
    const auto cooked = cooked_.find(asset);
    const auto shader_value = shaders_.find(asset);
    return {
        cooked == cooked_.end() ? nullptr : cooked->second,
        shader_value == shaders_.end() ? nullptr : shader_value->second};
}

std::vector<ReloadDiagnostic> ProductionReloadService::diagnostics() const {
    std::scoped_lock lock(mutex_);
    return diagnostics_;
}

std::vector<std::string> ProductionReloadService::editor_diagnostics() const {
    const auto values = diagnostics();
    std::vector<std::string> result;
    result.reserve(values.size());
    for (const auto& value : values) {
        result.push_back(std::string(value.success ? "[ok] " : "[error] ") +
                         stage_name(value.stage) + ": " + value.message);
    }
    return result;
}

std::filesystem::path ProductionReloadService::source_path(VertexHandle asset) const {
    if (!graph_.graph().valid(asset)) throw std::out_of_range("reload asset is stale");
    auto path = std::filesystem::path(graph_.graph().component<AssetRecord>(asset).source_path);
    if (path.empty()) throw std::runtime_error("asset source path is empty");
    return path.is_absolute() ? path.lexically_normal() : (source_root_ / path).lexically_normal();
}

void ProductionReloadService::record(VertexHandle asset, ReloadStage stage, bool success,
                                     std::string message) {
    std::scoped_lock lock(mutex_);
    diagnostics_.push_back({asset, stage, success, std::move(message)});
}

void ProductionReloadService::cook_asset(VertexHandle asset, FileChange change) {
    try {
        if (change == FileChange::removed) throw std::runtime_error("source file was removed");
        auto source = read_file(source_path(asset));
        if (source.empty()) throw std::runtime_error("source file is empty");
        const auto record_value = graph_.graph().component<AssetRecord>(asset);
        std::vector<Uuid> dependencies;
        for (const auto dependency : graph_.graph().adjacent(asset, Relation::reference))
            dependencies.push_back(graph_.graph().uuid(dependency));
        PackageBuilder builder;
        builder.add({
            .uuid = graph_.graph().uuid(asset),
            .type = meta::type_id<AssetRecord>,
            .schema_version = AssetRecord::schema_version,
            .compression = Compression::zstd,
            .dependencies = std::move(dependencies),
            .payload = source});
        auto artifact = std::make_shared<CookedArtifact>();
        {
            std::scoped_lock lock(mutex_);
            artifact->revision = next_revision_++;
        }
        artifact->source_hash = source_hash(source);
        artifact->package = builder.build();
        if (record_value.kind == AssetKind::shader_module || graph_asset(record_value.kind)) {
            std::scoped_lock lock(mutex_);
            pending_.insert_or_assign(asset, std::move(artifact));
        } else {
            const auto revision = artifact->revision;
            {
                std::scoped_lock lock(mutex_);
                cooked_.insert_or_assign(asset, std::move(artifact));
            }
            record(asset, ReloadStage::cook, true,
                   source_path(asset).string() + " -> revision " + std::to_string(revision));
        }
    } catch (const std::exception& error) {
        {
            std::scoped_lock lock(mutex_);
            pending_.erase(asset);
        }
        record(asset, ReloadStage::cook, false,
               asset_label(graph_, asset) + ": " + error.what() + "; previous artifact retained");
        throw;
    }
}

void ProductionReloadService::compile_shader(VertexHandle asset, FileChange) {
    try {
        std::shared_ptr<const CookedArtifact> pending;
        {
            std::scoped_lock lock(mutex_);
            const auto found = pending_.find(asset);
            if (found == pending_.end()) throw std::logic_error("shader Cook stage did not complete");
            pending = found->second;
        }
        PackageReader package(pending->package);
        const auto source = package.payload(graph_.graph().uuid(asset));
        const std::string_view text(reinterpret_cast<const char*>(source.data()), source.size());
        auto compiled = std::make_shared<ShaderArtifact>();
        compiled->revision = pending->revision;
        compiled->entry_point = "main";
        compiled->spirv = slang_.compile_spirv(text, compiled->entry_point);
        {
            std::scoped_lock lock(mutex_);
            cooked_.insert_or_assign(asset, pending);
            shaders_.insert_or_assign(asset, std::move(compiled));
            pending_.erase(asset);
        }
        record(asset, ReloadStage::shader, true,
               source_path(asset).string() + " -> revision " +
               std::to_string(pending->revision));
    } catch (const std::exception& error) {
        {
            std::scoped_lock lock(mutex_);
            pending_.erase(asset);
        }
        record(asset, ReloadStage::shader, false,
               asset_label(graph_, asset) + ": " + error.what() +
               "; previous shader and Cook artifacts retained");
        throw;
    }
}

void ProductionReloadService::compile_graph(VertexHandle asset, FileChange) {
    try {
        std::shared_ptr<const CookedArtifact> pending;
        {
            std::scoped_lock lock(mutex_);
            const auto found = pending_.find(asset);
            if (found == pending_.end()) throw std::logic_error("graph Cook stage did not complete");
            pending = found->second;
            cooked_.insert_or_assign(asset, pending);
            pending_.erase(asset);
        }
        record(asset, ReloadStage::graph, true,
               source_path(asset).string() + " -> revision " +
               std::to_string(pending->revision));
    } catch (const std::exception& error) {
        {
            std::scoped_lock lock(mutex_);
            pending_.erase(asset);
        }
        record(asset, ReloadStage::graph, false,
               asset_label(graph_, asset) + ": " + error.what() +
               "; previous graph artifact retained");
        throw;
    }
}

} // namespace graph_engine::asset
