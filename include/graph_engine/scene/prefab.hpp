#pragma once

#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace graph_engine::scene {

using Properties = std::unordered_map<std::string, std::string>;

struct PrimOpinion {
    std::string path;
    std::string reference;
    Properties properties;
};

struct PrefabLayer {
    std::string name;
    std::vector<std::string> sublayers;
    std::vector<PrimOpinion> prims;
};

class PrefabComposer {
public:
    void add(PrefabLayer layer) {
        if (layer.name.empty() || layers_.contains(layer.name)) throw std::invalid_argument("duplicate prefab layer");
        layers_.emplace(layer.name, std::move(layer));
    }

    [[nodiscard]] std::unordered_map<std::string, Properties> compose(std::string_view layer) const {
        std::unordered_set<std::string> stack;
        return compose_layer(std::string(layer), stack);
    }

private:
    static void merge(std::unordered_map<std::string, Properties>& target,
                      const std::unordered_map<std::string, Properties>& source,
                      std::string_view mount = {}) {
        for (const auto& [path, properties] : source) {
            const auto mounted = mount.empty() ? path : std::string(mount) + (path == "/" ? "" : path);
            auto& destination = target[mounted];
            for (const auto& [name, value] : properties) destination[name] = value;
        }
    }
    [[nodiscard]] std::unordered_map<std::string, Properties>
    compose_layer(const std::string& name, std::unordered_set<std::string>& stack) const {
        const auto found = layers_.find(name);
        if (found == layers_.end()) throw std::runtime_error("missing prefab layer: " + name);
        if (!stack.insert(name).second) throw std::runtime_error("prefab composition cycle: " + name);
        std::unordered_map<std::string, Properties> result;
        for (const auto& sublayer : found->second.sublayers) merge(result, compose_layer(sublayer, stack));
        for (const auto& prim : found->second.prims) {
            if (!prim.reference.empty()) merge(result, compose_layer(prim.reference, stack), prim.path);
            auto& properties = result[prim.path];
            for (const auto& [key, value] : prim.properties) properties[key] = value;
        }
        stack.erase(name);
        return result;
    }
    std::unordered_map<std::string, PrefabLayer> layers_;
};

} // namespace graph_engine::scene
