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

struct Binding {
    std::string name;
    std::string type;
    Frequency frequency;
    std::uint32_t set;
    std::uint32_t binding;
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
            if (const auto found = known.find(resource.name); found != known.end()) {
                const auto& binding = result.bindings[found->second];
                if (binding.type != resource.type || binding.frequency != frequency)
                    throw std::runtime_error("root signature resource mismatch: " + resource.name);
                continue;
            }
            const auto set = static_cast<std::uint32_t>(frequency);
            known.emplace(resource.name, result.bindings.size());
            result.bindings.push_back({resource.name, resource.type, frequency, set, next[set]++});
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
};

} // namespace graph_engine::shader
