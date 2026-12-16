#pragma once

#include <cassert>
#include <cstddef>
#include <vector>

namespace ogc {

/// Dense two-dimensional storage where consecutive row indices are contiguous in each column.
template <typename T> class ColumnMajorArray2D {
  public:
    void assign(std::size_t columns, std::size_t rows, const T& value = T{}) {
        columns_ = columns;
        rows_ = rows;
        values_.assign(columns * rows, value);
    }

    [[nodiscard]] T* column_data(std::size_t column) noexcept {
        assert(column < columns_);
        return values_.data() + column * rows_;
    }

    [[nodiscard]] const T* column_data(std::size_t column) const noexcept {
        assert(column < columns_);
        return values_.data() + column * rows_;
    }

    [[nodiscard]] T& operator()(std::size_t column, std::size_t row) noexcept {
        assert(column < columns_ && row < rows_);
        return values_[column * rows_ + row];
    }

    [[nodiscard]] const T& operator()(std::size_t column, std::size_t row) const noexcept {
        assert(column < columns_ && row < rows_);
        return values_[column * rows_ + row];
    }

  private:
    std::size_t columns_ = 0;
    std::size_t rows_ = 0;
    std::vector<T> values_;
};

} // namespace ogc
