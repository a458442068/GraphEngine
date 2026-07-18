#pragma once

#include "graph_engine/asset/hot_reload.hpp"
#include "graph_engine/asset/package.hpp"
#include "graph_engine/shader/slang_compiler.hpp"

#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace graph_engine::asset {

enum class ReloadStage : std::uint8_t { cook, shader, graph };

struct ReloadDiagnostic {
    VertexHandle asset;
    ReloadStage stage = ReloadStage::cook;
    bool success = false;
    std::string message;
};

struct CookedArtifact {
    std::uint64_t revision = 0;
    std::uint64_t source_hash = 0;
    std::vector<std::byte> package;
};

struct ShaderArtifact {
    std::uint64_t revision = 0;
    std::string entry_point;
    std::vector<std::uint32_t> spirv;
};

struct ShaderReloadSnapshot {
    std::shared_ptr<const CookedArtifact> cooked;
    std::shared_ptr<const ShaderArtifact> shader;
};

class ProductionReloadService {
public:
    explicit ProductionReloadService(const AssetGraph& graph,
                                     std::filesystem::path source_root = {});

    [[nodiscard]] ReloadHandlers handlers();
    [[nodiscard]] std::shared_ptr<const CookedArtifact> cooked(VertexHandle asset) const;
    [[nodiscard]] std::shared_ptr<const ShaderArtifact> shader(VertexHandle asset) const;
    [[nodiscard]] ShaderReloadSnapshot shader_snapshot(VertexHandle asset) const;
    [[nodiscard]] std::vector<ReloadDiagnostic> diagnostics() const;
    [[nodiscard]] std::vector<std::string> editor_diagnostics() const;

private:
    void cook_asset(VertexHandle asset, FileChange change);
    void compile_shader(VertexHandle asset, FileChange change);
    void compile_graph(VertexHandle asset, FileChange change);
    [[nodiscard]] std::filesystem::path source_path(VertexHandle asset) const;
    void record(VertexHandle asset, ReloadStage stage, bool success, std::string message);

    const AssetGraph& graph_;
    std::filesystem::path source_root_;
    shader::SlangCompiler slang_;
    mutable std::mutex mutex_;
    std::uint64_t next_revision_ = 1;
    std::unordered_map<VertexHandle, std::shared_ptr<const CookedArtifact>> cooked_;
    std::unordered_map<VertexHandle, std::shared_ptr<const CookedArtifact>> pending_;
    std::unordered_map<VertexHandle, std::shared_ptr<const ShaderArtifact>> shaders_;
    std::vector<ReloadDiagnostic> diagnostics_;
};

} // namespace graph_engine::asset
