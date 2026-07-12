#pragma once

#include "graph_engine/meta/schema.hpp"

#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

namespace graph_engine::meta {

class BinaryWriter {
public:
    template <class T>
    void write_trivial(const T& value) requires std::is_trivially_copyable_v<T> {
        const auto bytes = std::as_bytes(std::span{&value, 1});
        data_.insert(data_.end(), bytes.begin(), bytes.end());
    }
    void write_bytes(std::span<const std::byte> bytes) { data_.insert(data_.end(), bytes.begin(), bytes.end()); }
    [[nodiscard]] const std::vector<std::byte>& data() const noexcept { return data_; }
private:
    std::vector<std::byte> data_;
};

class BinaryReader {
public:
    explicit BinaryReader(std::span<const std::byte> data) : data_(data) {}
    template <class T>
    T read_trivial() requires std::is_trivially_copyable_v<T> {
        if (offset_ + sizeof(T) > data_.size()) throw std::runtime_error("truncated binary object");
        T value;
        std::memcpy(&value, data_.data() + offset_, sizeof(T));
        offset_ += sizeof(T);
        return value;
    }
    [[nodiscard]] std::span<const std::byte> read_bytes(std::size_t size) {
        if (offset_ + size > data_.size()) throw std::runtime_error("truncated binary object");
        const auto result = data_.subspan(offset_, size);
        offset_ += size;
        return result;
    }
private:
    std::span<const std::byte> data_;
    std::size_t offset_ = 0;
};

template <class T> void write_value(BinaryWriter&, const T&);
template <class T> T read_value(BinaryReader&);

template <class T>
void write_value(BinaryWriter& writer, const T& value) {
    if constexpr (std::is_arithmetic_v<T> || std::is_enum_v<T>) {
        writer.write_trivial(value);
    } else if constexpr (std::same_as<T, std::string>) {
        writer.write_trivial(static_cast<std::uint64_t>(value.size()));
        writer.write_bytes(std::as_bytes(std::span{value.data(), value.size()}));
    } else if constexpr (requires { typename T::value_type; value.size(); value.begin(); } &&
                         !std::same_as<T, std::string>) {
        writer.write_trivial(static_cast<std::uint64_t>(value.size()));
        for (const auto& element : value) write_value(writer, element);
    } else if constexpr (ReflectedType<T>) {
        for_each_field(value, [&](std::string_view, const auto& field) { write_value(writer, field); });
    } else {
        static_assert(std::is_void_v<T>, "unsupported reflected binary field type");
    }
}

template <class T>
T read_value(BinaryReader& reader) {
    if constexpr (std::is_arithmetic_v<T> || std::is_enum_v<T>) {
        return reader.read_trivial<T>();
    } else if constexpr (std::same_as<T, std::string>) {
        const auto size = reader.read_trivial<std::uint64_t>();
        const auto bytes = reader.read_bytes(size);
        return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
    } else if constexpr (requires { typename T::value_type; T{}; }) {
        const auto size = reader.read_trivial<std::uint64_t>();
        T result;
        result.reserve(size);
        for (std::uint64_t i = 0; i < size; ++i) result.push_back(read_value<typename T::value_type>(reader));
        return result;
    } else if constexpr (ReflectedType<T>) {
        T result{};
        for_each_field(result, [&](std::string_view, auto& field) {
            using Field = std::remove_cvref_t<decltype(field)>;
            field = read_value<Field>(reader);
        });
        return result;
    } else {
        static_assert(std::is_void_v<T>, "unsupported reflected binary field type");
    }
}

template <ReflectedType T>
std::vector<std::byte> serialize(const T& value) {
    BinaryWriter writer;
    writer.write_trivial(type_id<T>);
    writer.write_trivial(static_cast<std::uint32_t>(T::schema_version));
    write_value(writer, value);
    return writer.data();
}

template <ReflectedType T>
T deserialize(std::span<const std::byte> bytes) {
    BinaryReader reader(bytes);
    if (reader.read_trivial<TypeId>() != type_id<T>) throw std::runtime_error("binary TypeId mismatch");
    const auto version = reader.read_trivial<std::uint32_t>();
    if (version != T::schema_version) throw std::runtime_error("missing schema migration");
    return read_value<T>(reader);
}

} // namespace graph_engine::meta
