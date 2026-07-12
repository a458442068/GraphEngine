#pragma once

#include <array>
#include <charconv>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>

namespace graph_engine {

struct Uuid {
    std::array<std::byte, 16> bytes{};

    auto operator<=>(const Uuid&) const = default;
    [[nodiscard]] bool empty() const noexcept {
        for (const auto byte : bytes) if (byte != std::byte{}) return false;
        return true;
    }

    [[nodiscard]] static Uuid random() {
        thread_local std::mt19937_64 engine{std::random_device{}()};
        Uuid result;
        for (std::size_t offset = 0; offset < 16; offset += 8) {
            const auto value = engine();
            for (std::size_t i = 0; i < 8; ++i) {
                result.bytes[offset + i] = static_cast<std::byte>(value >> (i * 8U));
            }
        }
        result.bytes[6] = (result.bytes[6] & std::byte{0x0f}) | std::byte{0x40};
        result.bytes[8] = (result.bytes[8] & std::byte{0x3f}) | std::byte{0x80};
        return result;
    }

    [[nodiscard]] static std::optional<Uuid> parse(std::string_view text) {
        if (text.size() != 36 || text[8] != '-' || text[13] != '-' || text[18] != '-' || text[23] != '-') {
            return std::nullopt;
        }
        Uuid result;
        std::size_t output = 0;
        for (std::size_t input = 0; input < text.size();) {
            if (text[input] == '-') { ++input; continue; }
            unsigned value = 0;
            const auto parsed = std::from_chars(text.data() + input, text.data() + input + 2, value, 16);
            if (parsed.ec != std::errc{} || parsed.ptr != text.data() + input + 2) return std::nullopt;
            result.bytes[output++] = static_cast<std::byte>(value);
            input += 2;
        }
        return result;
    }

    [[nodiscard]] std::string str() const {
        constexpr char digits[] = "0123456789abcdef";
        std::string result;
        result.reserve(36);
        for (std::size_t i = 0; i < bytes.size(); ++i) {
            if (i == 4 || i == 6 || i == 8 || i == 10) result.push_back('-');
            const auto value = std::to_integer<unsigned>(bytes[i]);
            result.push_back(digits[value >> 4U]);
            result.push_back(digits[value & 0x0fU]);
        }
        return result;
    }
};
} // namespace graph_engine

template <>
struct std::hash<graph_engine::Uuid> {
    std::size_t operator()(const graph_engine::Uuid& value) const noexcept {
        std::size_t hash = 1469598103934665603ULL;
        for (const auto byte : value.bytes) {
            hash ^= std::to_integer<unsigned char>(byte);
            hash *= 1099511628211ULL;
        }
        return hash;
    }
};
