// Table with a fixed number of columns.
#pragma once
#include <vector>

namespace flaci {

template <typename T>
class Grid {
public:
    Grid() = default;
    Grid(int rows, int columns) : m_rows(rows), m_columns(columns), m_cells(size_t(rows) * size_t(columns)) {}

    int rows() const { return m_rows; }
    int columns() const { return m_columns; }
    T &operator[](int row, int column) { return m_cells[index(row, column)]; }
    const T &operator[](int row, int column) const { return m_cells[index(row, column)]; }

private:
    size_t index(int row, int column) const { return size_t(row) * size_t(m_columns) + size_t(column); }

    int m_rows = 0, m_columns = 0;
    std::vector<T> m_cells;
};

} // namespace flaci
