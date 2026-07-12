#pragma once

#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace graph_engine::shader {

enum class Stage : std::uint8_t { vertex, fragment, compute };

struct Port {
    std::string name;
    std::string type;
    bool optional = false;
};

struct Resource {
    std::string name;
    std::string type;
    std::string frequency;
};

struct Module {
    std::string name;
    Stage stage;
    std::vector<Port> inputs;
    std::vector<Port> outputs;
    std::vector<Resource> resources;
    std::string source;
};

struct Connection {
    std::size_t producer;
    std::size_t consumer;
    std::string port;
};

struct Program {
    Stage stage;
    std::vector<std::string> modules;
    std::vector<Connection> connections;
    std::vector<Resource> resources;
    std::string source;
};

class ShaderGraph {
public:
    void add(Module module) {
        if (module.name.empty()) throw std::invalid_argument("shader module name cannot be empty");
        modules_.push_back(std::move(module));
    }

    [[nodiscard]] Program compile(Stage stage) const {
        Program result{stage, {}, {}, {}, {}};
        std::vector<std::size_t> selected;
        for (std::size_t i = 0; i < modules_.size(); ++i) if (modules_[i].stage == stage) selected.push_back(i);
        if (selected.empty()) throw std::runtime_error("shader graph has no modules for requested stage");

        for (std::size_t order = 0; order < selected.size(); ++order) {
            const auto module_index = selected[order];
            const auto& module = modules_[module_index];
            for (const auto& input : module.inputs) {
                std::vector<std::size_t> producers;
                for (std::size_t previous = 0; previous < order; ++previous) {
                    const auto candidate = selected[previous];
                    for (const auto& output : modules_[candidate].outputs)
                        if (output.name == input.name && output.type == input.type) producers.push_back(candidate);
                }
                if (producers.empty() && !input.optional)
                    throw std::runtime_error("missing shader input: " + module.name + "." + input.name);
                if (producers.size() > 1)
                    throw std::runtime_error("ambiguous shader input: " + module.name + "." + input.name);
                if (!producers.empty()) result.connections.push_back({producers.front(), module_index, input.name});
            }
            result.modules.push_back(module.name);
            result.source += "// module: " + module.name + "\n" + module.source + "\n";
            for (const auto& resource : module.resources) {
                const auto found = std::find_if(result.resources.begin(), result.resources.end(),
                    [&](const auto& existing) { return existing.name == resource.name; });
                if (found == result.resources.end()) result.resources.push_back(resource);
                else if (found->type != resource.type || found->frequency != resource.frequency)
                    throw std::runtime_error("incompatible shader resource declaration: " + resource.name);
            }
        }
        return result;
    }

private:
    std::vector<Module> modules_;
};

} // namespace graph_engine::shader
