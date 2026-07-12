#pragma once

#include <meta>

#include <array>
#include <cstdint>
#include <string_view>
#include <type_traits>
#include <vector>

namespace graph_engine::meta {

using TypeId = std::uint64_t;

consteval TypeId fnv1a(std::string_view text) {
    TypeId hash = 1469598103934665603ULL;
    for (const char value : text) {
        hash ^= static_cast<unsigned char>(value);
        hash *= 1099511628211ULL;
    }
    return hash;
}

template <class T>
concept ReflectedType = requires {
    { T::persistent_name } -> std::convertible_to<std::string_view>;
    { T::schema_version } -> std::convertible_to<std::uint32_t>;
};

template <ReflectedType T>
inline constexpr TypeId type_id = fnv1a(T::persistent_name);

struct FieldSchema {
    std::string_view name;
    std::string_view type_name;
};

template <ReflectedType T>
consteval auto fields() {
    static constexpr auto members = std::define_static_array(
        std::meta::nonstatic_data_members_of(^^T, std::meta::access_context::unchecked()));
    std::array<FieldSchema, members.size()> result{};
    std::size_t index = 0;
    template for (constexpr auto member : members) {
        result[index++] = {std::meta::identifier_of(member),
                           std::meta::display_string_of(std::meta::type_of(member))};
    }
    return result;
}

template <ReflectedType T, class Function>
constexpr void for_each_field(T& value, Function&& function) {
    template for (constexpr auto member : std::define_static_array(
        std::meta::nonstatic_data_members_of(^^T, std::meta::access_context::unchecked()))) {
        function(std::meta::identifier_of(member), value.[:member:]);
    }
}

template <ReflectedType T, class Function>
constexpr void for_each_field(const T& value, Function&& function) {
    template for (constexpr auto member : std::define_static_array(
        std::meta::nonstatic_data_members_of(^^T, std::meta::access_context::unchecked()))) {
        function(std::meta::identifier_of(member), value.[:member:]);
    }
}

} // namespace graph_engine::meta
