#pragma once

#include "graph_engine/core/uuid.hpp"
#include "graph_engine/meta/binary.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

#ifdef GRAPH_ENGINE_HAS_ZSTD
#include <zstd.h>
#endif

namespace graph_engine::asset {

enum class Compression : std::uint8_t { none, zstd };

struct PackageEntry {
    Uuid uuid;
    meta::TypeId type;
    std::uint32_t schema_version;
    Compression compression;
    std::vector<Uuid> dependencies;
    std::vector<std::byte> payload;
};

class PackageBuilder {
public:
    void add(PackageEntry entry) {
        if (entry.uuid.empty()) throw std::invalid_argument("package entry requires UUID");
#ifndef GRAPH_ENGINE_HAS_ZSTD
        if (entry.compression == Compression::zstd) throw std::runtime_error("zstd support is unavailable");
#endif
        entries_.push_back(std::move(entry));
    }

    [[nodiscard]] std::vector<std::byte> build() const {
        constexpr std::array<std::byte, 8> magic{
            std::byte{'G'}, std::byte{'E'}, std::byte{'P'}, std::byte{'A'},
            std::byte{'C'}, std::byte{'K'}, std::byte{0}, std::byte{1}};
        std::vector<std::vector<std::byte>> stored;
        stored.reserve(entries_.size());
        for (const auto& entry : entries_) {
            if (entry.compression == Compression::none) stored.push_back(entry.payload);
#ifdef GRAPH_ENGINE_HAS_ZSTD
            else {
                std::vector<std::byte> compressed(ZSTD_compressBound(entry.payload.size()));
                const auto size = ZSTD_compress(compressed.data(), compressed.size(), entry.payload.data(),
                                                entry.payload.size(), 3);
                if (ZSTD_isError(size)) throw std::runtime_error(ZSTD_getErrorName(size));
                compressed.resize(size);
                stored.push_back(std::move(compressed));
            }
#endif
        }
        std::uint64_t toc_size = 0;
        for (const auto& entry : entries_) toc_size += 57 + entry.dependencies.size() * 16;
        const std::uint64_t header_size = 8 + 4 + 4 + 8;
        std::uint64_t blob_offset = align(header_size + toc_size, 16);

        meta::BinaryWriter writer;
        writer.write_bytes(magic);
        writer.write_trivial<std::uint32_t>(1);
        writer.write_trivial(static_cast<std::uint32_t>(entries_.size()));
        writer.write_trivial(blob_offset);
        std::vector<std::uint64_t> offsets;
        for (const auto& entry : entries_) {
            offsets.push_back(blob_offset);
            writer.write_bytes(entry.uuid.bytes);
            writer.write_trivial(entry.type);
            writer.write_trivial(entry.schema_version);
            writer.write_trivial(entry.compression);
            writer.write_trivial(static_cast<std::uint32_t>(entry.dependencies.size()));
            writer.write_trivial(blob_offset);
            writer.write_trivial(static_cast<std::uint64_t>(stored[offsets.size() - 1].size()));
            writer.write_trivial(static_cast<std::uint64_t>(entry.payload.size()));
            for (const auto& dependency : entry.dependencies) writer.write_bytes(dependency.bytes);
            blob_offset = align(blob_offset + stored[offsets.size() - 1].size(), 16);
        }
        auto result = writer.data();
        result.resize(offsets.empty() ? align(header_size + toc_size, 16) : offsets.front());
        for (std::size_t i = 0; i < entries_.size(); ++i) {
            result.resize(offsets[i]);
            result.insert(result.end(), stored[i].begin(), stored[i].end());
            result.resize(align(result.size(), 16));
        }
        return result;
    }

private:
    static std::uint64_t align(std::uint64_t value, std::uint64_t alignment) {
        return (value + alignment - 1) & ~(alignment - 1);
    }
    std::vector<PackageEntry> entries_;
};

class PackageReader {
public:
    explicit PackageReader(std::span<const std::byte> bytes) : bytes_(bytes) {
        meta::BinaryReader reader(bytes);
        const auto magic = reader.read_bytes(8);
        constexpr char expected[] = "GEPACK";
        if (std::memcmp(magic.data(), expected, 6) != 0) throw std::runtime_error("invalid package magic");
        if (reader.read_trivial<std::uint32_t>() != 1) throw std::runtime_error("unsupported package version");
        const auto count = reader.read_trivial<std::uint32_t>();
        (void)reader.read_trivial<std::uint64_t>();
        for (std::uint32_t i = 0; i < count; ++i) {
            Entry entry;
            const auto uuid = reader.read_bytes(16);
            std::memcpy(entry.uuid.bytes.data(), uuid.data(), 16);
            entry.type = reader.read_trivial<meta::TypeId>();
            entry.schema_version = reader.read_trivial<std::uint32_t>();
            entry.compression = reader.read_trivial<Compression>();
            const auto dependencies = reader.read_trivial<std::uint32_t>();
            entry.offset = reader.read_trivial<std::uint64_t>();
            entry.size = reader.read_trivial<std::uint64_t>();
            entry.original_size = reader.read_trivial<std::uint64_t>();
            for (std::uint32_t dependency = 0; dependency < dependencies; ++dependency)
                entry.dependency_bytes.push_back(reader.read_bytes(16));
            if (entry.offset > bytes.size() || entry.size > bytes.size() - entry.offset)
                throw std::runtime_error("package entry is out of bounds");
            entries_.push_back(std::move(entry));
        }
    }

    [[nodiscard]] std::vector<std::byte> payload(const Uuid& uuid) const {
        for (const auto& entry : entries_) if (entry.uuid == uuid) {
            const auto stored = bytes_.subspan(entry.offset, entry.size);
            if (entry.compression == Compression::none) return {stored.begin(), stored.end()};
#ifdef GRAPH_ENGINE_HAS_ZSTD
            std::vector<std::byte> result(entry.original_size);
            const auto size = ZSTD_decompress(result.data(), result.size(), stored.data(), stored.size());
            if (ZSTD_isError(size) || size != result.size()) throw std::runtime_error("invalid zstd package entry");
            return result;
#else
            throw std::runtime_error("zstd support is unavailable");
#endif
        }
        throw std::out_of_range("package UUID not found");
    }
    [[nodiscard]] std::size_t size() const noexcept { return entries_.size(); }

private:
    struct Entry {
        Uuid uuid;
        meta::TypeId type;
        std::uint32_t schema_version;
        Compression compression;
        std::uint64_t offset;
        std::uint64_t size;
        std::uint64_t original_size;
        std::vector<std::span<const std::byte>> dependency_bytes;
    };
    std::span<const std::byte> bytes_;
    std::vector<Entry> entries_;
};

} // namespace graph_engine::asset
