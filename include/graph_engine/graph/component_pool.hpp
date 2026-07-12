#pragma once

#include "graph_engine/core/handle.hpp"
#include "graph_engine/meta/schema.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

namespace graph_engine {

class ComponentPoolBase {
public:
    virtual ~ComponentPoolBase() = default;
    virtual void erase(VertexHandle vertex) = 0;
    [[nodiscard]] virtual bool contains(VertexHandle vertex) const = 0;
};

template <meta::ReflectedType T>
class ReflectedSoAPool final : public ComponentPoolBase {
    class ColumnBase {
    public:
        virtual ~ColumnBase() = default;
        virtual void append(const T& value) = 0;
        virtual void assign(std::size_t row, T& value) const = 0;
        virtual void replace(std::size_t row, const T& value) = 0;
        virtual void swap_erase(std::size_t row) = 0;
    };

    template <std::meta::info Member>
    class Column final : public ColumnBase {
        using Value = [:std::meta::type_of(Member):];
    public:
        void append(const T& value) override { values_.push_back(value.[:Member:]); }
        void assign(std::size_t row, T& value) const override { value.[:Member:] = values_.at(row); }
        void replace(std::size_t row, const T& value) override { values_.at(row) = value.[:Member:]; }
        void swap_erase(std::size_t row) override {
            if (row + 1 != values_.size()) values_[row] = std::move(values_.back());
            values_.pop_back();
        }
    private:
        std::vector<Value> values_;
    };

public:
    ReflectedSoAPool() {
        template for (constexpr auto member : std::define_static_array(
            std::meta::nonstatic_data_members_of(^^T, std::meta::access_context::unchecked()))) {
            columns_.push_back(std::make_unique<Column<member>>());
        }
    }

    void set(VertexHandle vertex, const T& value) {
        if (const auto found = sparse_.find(vertex); found != sparse_.end()) {
            for (auto& column : columns_) column->replace(found->second, value);
            return;
        }
        const auto row = dense_.size();
        dense_.push_back(vertex);
        sparse_.emplace(vertex, row);
        for (auto& column : columns_) column->append(value);
    }

    [[nodiscard]] T get(VertexHandle vertex) const {
        const auto found = sparse_.find(vertex);
        if (found == sparse_.end()) throw std::out_of_range("component not found");
        T result{};
        for (const auto& column : columns_) column->assign(found->second, result);
        return result;
    }

    void erase(VertexHandle vertex) override {
        const auto found = sparse_.find(vertex);
        if (found == sparse_.end()) return;
        const auto row = found->second;
        const auto moved = dense_.back();
        for (auto& column : columns_) column->swap_erase(row);
        if (row + 1 != dense_.size()) {
            dense_[row] = moved;
            sparse_[moved] = row;
        }
        dense_.pop_back();
        sparse_.erase(found);
    }

    [[nodiscard]] bool contains(VertexHandle vertex) const override { return sparse_.contains(vertex); }
    [[nodiscard]] std::size_t size() const noexcept { return dense_.size(); }

private:
    std::vector<VertexHandle> dense_;
    std::unordered_map<VertexHandle, std::size_t> sparse_;
    std::vector<std::unique_ptr<ColumnBase>> columns_;
};

} // namespace graph_engine
