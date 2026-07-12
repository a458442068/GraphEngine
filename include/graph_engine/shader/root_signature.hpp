#pragma once

#include "graph_engine/shader/shader_graph.hpp"

#include <array>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

namespace graph_engine::shader {

enum class Frequency : std::uint8_t { frame, view, material, instance };
enum class DescriptorKind : std::uint8_t {
    constant_buffer,
    sampled_image,
    storage_image,
    sampler,
    storage_buffer
};

enum class ShaderVisibility : std::uint8_t {
    none = 0,
    vertex = 1U << 0U,
    fragment = 1U << 1U,
    compute = 1U << 2U
};

constexpr ShaderVisibility operator|(ShaderVisibility lhs, ShaderVisibility rhs) noexcept {
    return static_cast<ShaderVisibility>(static_cast<std::uint8_t>(lhs) |
                                         static_cast<std::uint8_t>(rhs));
}

constexpr ShaderVisibility& operator|=(ShaderVisibility& lhs, ShaderVisibility rhs) noexcept {
    lhs = lhs | rhs;
    return lhs;
}

struct Binding {
    std::string name;
    std::string type;
    DescriptorKind descriptor;
    Frequency frequency;
    std::uint32_t set;
    std::uint32_t binding;
    ShaderVisibility visibility;
};

struct RootSignature {
    std::vector<Binding> bindings;
};

class RootSignatureCompiler {
public:
    [[nodiscard]] RootSignature compile(const std::vector<Program>& programs) const {
        RootSignature result;
        std::array<std::uint32_t, 4> next{};
        std::unordered_map<std::string, std::size_t> known;
        for (const auto& program : programs) for (const auto& resource : program.resources) {
            const auto frequency = parse_frequency(resource.frequency);
            const auto descriptor = parse_descriptor(resource.type);
            if (const auto found = known.find(resource.name); found != known.end()) {
                auto& binding = result.bindings[found->second];
                if (binding.type != resource.type || binding.descriptor != descriptor ||
                    binding.frequency != frequency)
                    throw std::runtime_error("root signature resource mismatch: " + resource.name);
                binding.visibility |= visibility(program.stage);
                continue;
            }
            const auto set = static_cast<std::uint32_t>(frequency);
            known.emplace(resource.name, result.bindings.size());
            result.bindings.push_back({resource.name, resource.type, descriptor, frequency, set,
                                       next[set]++, visibility(program.stage)});
        }
        return result;
    }

private:
    static Frequency parse_frequency(const std::string& value) {
        if (value == "PerFrame") return Frequency::frame;
        if (value == "PerView") return Frequency::view;
        if (value == "PerMaterial") return Frequency::material;
        if (value == "PerInstance") return Frequency::instance;
        throw std::runtime_error("unknown descriptor frequency: " + value);
    }
    static DescriptorKind parse_descriptor(const std::string& value) {
        if (value == "ConstantBuffer") return DescriptorKind::constant_buffer;
        if (value == "Texture2D") return DescriptorKind::sampled_image;
        if (value == "RWTexture2D") return DescriptorKind::storage_image;
        if (value == "SamplerState") return DescriptorKind::sampler;
        if (value == "StructuredBuffer" || value == "RWStructuredBuffer")
            return DescriptorKind::storage_buffer;
        throw std::runtime_error("unknown shader resource type: " + value);
    }
    static ShaderVisibility visibility(Stage stage) {
        switch (stage) {
        case Stage::vertex: return ShaderVisibility::vertex;
        case Stage::fragment: return ShaderVisibility::fragment;
        case Stage::compute: return ShaderVisibility::compute;
        }
        throw std::logic_error("unknown shader stage");
    }
};

} // namespace graph_engine::shader
