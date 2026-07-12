#pragma once

#include <compare>
#include <cstdint>
#include <functional>
#include <limits>

namespace graph_engine {

template <class Tag>
struct Handle {
    std::uint32_t index = std::numeric_limits<std::uint32_t>::max();
    std::uint32_t generation = 0;

    [[nodiscard]] constexpr explicit operator bool() const noexcept {
        return index != std::numeric_limits<std::uint32_t>::max();
    }

    auto operator<=>(const Handle&) const = default;
};

struct VertexTag;
struct EdgeTag;
using VertexHandle = Handle<VertexTag>;
using EdgeHandle = Handle<EdgeTag>;

} // namespace graph_engine

namespace std {
template <class Tag>
struct hash<graph_engine::Handle<Tag>> {
    std::size_t operator()(graph_engine::Handle<Tag> value) const noexcept {
        return (static_cast<std::size_t>(value.generation) << 32U) | value.index;
    }
};
} // namespace std
