#pragma once

#include "graph_engine/meta/schema.hpp"

#include <yyjson.h>

#include <cstdlib>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace graph_engine::meta {
namespace detail {

template <class T>
concept Sequence = requires(T value) {
    typename T::value_type;
    value.begin();
    value.end();
    value.push_back(std::declval<typename T::value_type>());
};

template <class T>
yyjson_mut_val* write_json(yyjson_mut_doc* document, const T& value) {
    if constexpr (std::same_as<T, bool>) {
        return yyjson_mut_bool(document, value);
    } else if constexpr (std::is_enum_v<T>) {
        return yyjson_mut_sint(document, static_cast<std::underlying_type_t<T>>(value));
    } else if constexpr (std::is_integral_v<T> && std::is_signed_v<T>) {
        return yyjson_mut_sint(document, static_cast<std::int64_t>(value));
    } else if constexpr (std::is_integral_v<T>) {
        return yyjson_mut_uint(document, static_cast<std::uint64_t>(value));
    } else if constexpr (std::is_floating_point_v<T>) {
        return yyjson_mut_real(document, static_cast<double>(value));
    } else if constexpr (std::same_as<T, std::string>) {
        return yyjson_mut_strncpy(document, value.data(), value.size());
    } else if constexpr (Sequence<T>) {
        auto* array = yyjson_mut_arr(document);
        for (const auto& element : value) yyjson_mut_arr_add_val(array, write_json(document, element));
        return array;
    } else if constexpr (ReflectedType<T>) {
        auto* object = yyjson_mut_obj(document);
        for_each_field(value, [&](std::string_view name, const auto& field) {
            auto* key = yyjson_mut_strncpy(document, name.data(), name.size());
            yyjson_mut_obj_add(object, key, write_json(document, field));
        });
        return object;
    } else {
        static_assert(std::is_void_v<T>, "unsupported reflected JSON field type");
    }
}

template <class T>
T read_json(const yyjson_val* value) {
    if constexpr (std::same_as<T, bool>) {
        if (!yyjson_is_bool(value)) throw std::runtime_error("expected JSON bool");
        return yyjson_get_bool(value);
    } else if constexpr (std::is_enum_v<T>) {
        if (!yyjson_is_int(value)) throw std::runtime_error("expected JSON enum integer");
        return static_cast<T>(yyjson_get_sint(value));
    } else if constexpr (std::is_integral_v<T> && std::is_signed_v<T>) {
        if (!yyjson_is_int(value)) throw std::runtime_error("expected JSON integer");
        return static_cast<T>(yyjson_get_sint(value));
    } else if constexpr (std::is_integral_v<T>) {
        if (!yyjson_is_int(value)) throw std::runtime_error("expected JSON unsigned integer");
        return static_cast<T>(yyjson_get_uint(value));
    } else if constexpr (std::is_floating_point_v<T>) {
        if (!yyjson_is_num(value)) throw std::runtime_error("expected JSON number");
        return static_cast<T>(yyjson_get_num(value));
    } else if constexpr (std::same_as<T, std::string>) {
        if (!yyjson_is_str(value)) throw std::runtime_error("expected JSON string");
        return {yyjson_get_str(value), yyjson_get_len(value)};
    } else if constexpr (Sequence<T>) {
        if (!yyjson_is_arr(value)) throw std::runtime_error("expected JSON array");
        T result;
        yyjson_arr_iter iterator = yyjson_arr_iter_with(value);
        while (auto* element = yyjson_arr_iter_next(&iterator))
            result.push_back(read_json<typename T::value_type>(element));
        return result;
    } else if constexpr (ReflectedType<T>) {
        if (!yyjson_is_obj(value)) throw std::runtime_error("expected JSON object");
        T result{};
        for_each_field(result, [&](std::string_view name, auto& field) {
            const auto key = std::string(name);
            const auto* member = yyjson_obj_get(value, key.c_str());
            if (!member) throw std::runtime_error("missing JSON field: " + key);
            using Field = std::remove_cvref_t<decltype(field)>;
            field = read_json<Field>(member);
        });
        return result;
    } else {
        static_assert(std::is_void_v<T>, "unsupported reflected JSON field type");
    }
}

} // namespace detail

template <ReflectedType T>
std::string to_json(const T& value, bool pretty = true) {
    auto* document = yyjson_mut_doc_new(nullptr);
    if (!document) throw std::bad_alloc();
    yyjson_mut_doc_set_root(document, detail::write_json(document, value));
    std::size_t size = 0;
    char* text = yyjson_mut_write(document, pretty ? YYJSON_WRITE_PRETTY_TWO_SPACES : YYJSON_WRITE_NOFLAG,
                                  &size);
    yyjson_mut_doc_free(document);
    if (!text) throw std::runtime_error("failed to write JSON");
    std::string result(text, size);
    std::free(text);
    return result;
}

template <ReflectedType T>
T from_json(std::string_view text) {
    auto* document = yyjson_read(text.data(), text.size(), YYJSON_READ_NOFLAG);
    if (!document) throw std::runtime_error("invalid JSON document");
    try {
        auto result = detail::read_json<T>(yyjson_doc_get_root(document));
        yyjson_doc_free(document);
        return result;
    } catch (...) {
        yyjson_doc_free(document);
        throw;
    }
}

} // namespace graph_engine::meta
