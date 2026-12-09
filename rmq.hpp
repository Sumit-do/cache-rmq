#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace rmq {

using Value = std::int32_t;

struct Query {
    int left;
    int right; // Inclusive, zero-based endpoints.
};

inline std::vector<int> floor_logs(int n) {
    std::vector<int> logs(n + 1);
    for (int i = 2; i <= n; ++i) logs[i] = 1 + logs[i / 2];
    return logs;
}

// Both layouts store exactly n * levels cells and build the same intervals.
template<bool level_major>
class SparseTable {
    int n;
    int levels;
    std::vector<Value> cells;

public:
    SparseTable(const std::vector<Value>& values, int num_levels)
        : n(static_cast<int>(values.size())), levels(num_levels),
          cells(static_cast<std::size_t>(n) * levels) {
        for (int i = 0; i < n; ++i) cells[offset(i, 0)] = values[i];
        for (int k = 1; k < levels; ++k) {
            const int half = 1 << (k - 1);
            for (int i = 0; i + 2 * half <= n; ++i) {
                cells[offset(i, k)] = std::min(cells[offset(i, k - 1)],
                                               cells[offset(i + half, k - 1)]);
            }
        }
    }

    std::size_t offset(int i, int k) const {
        if constexpr (level_major) return static_cast<std::size_t>(k) * n + i;
        return static_cast<std::size_t>(i) * levels + k;
    }

    Value answer(Query q, int k) const {
        const int last_start = q.right + 1 - (1 << k);
        return std::min(cells[offset(q.left, k)], cells[offset(last_start, k)]);
    }
};

template<bool level_major>
void in_order(const SparseTable<level_major>& table, const std::vector<int>& logs,
              const std::vector<Query>& queries, std::vector<Value>& out) {
    for (std::size_t i = 0; i < queries.size(); ++i) {
        const Query q = queries[i];
        out[i] = table.answer(q, logs[q.right - q.left + 1]);
    }
}

// Counting-sort query IDs by interval level. The original ID is the output index.
inline void grouped(const SparseTable<true>& table, const std::vector<int>& logs,
                    const std::vector<Query>& queries, std::vector<Value>& out) {
    const int levels = logs.back() + 1;
    std::vector<std::size_t> bounds(levels + 1);
    for (Query q : queries) ++bounds[1 + logs[q.right - q.left + 1]];
    for (int k = 0; k < levels; ++k) bounds[k + 1] += bounds[k];

    auto next = bounds;
    std::vector<std::size_t> ids(queries.size());
    for (std::size_t i = 0; i < queries.size(); ++i) {
        Query q = queries[i];
        const int k = logs[q.right - q.left + 1];
        ids[next[k]++] = i;
    }
    for (int k = 0; k < levels; ++k) {
        for (std::size_t j = bounds[k]; j < bounds[k + 1]; ++j) {
            const auto id = ids[j];
            out[id] = table.answer(queries[id], k);
        }
    }
}

} // namespace rmq
