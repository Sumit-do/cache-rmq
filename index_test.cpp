#include <cache_rmq/index.hpp>

#include <algorithm>
#include <atomic>
#include <iostream>
#include <random>
#include <sstream>
#include <thread>
#include <utility>

using cache_rmq::Index;
using cache_rmq::Range;

void check(bool pass, const char* message) {
    if (!pass) throw std::runtime_error(message);
}

template<class E, class F> void expect_error(F action) {
    try { action(); }
    catch (const E&) { return; }
    throw std::runtime_error("expected typed exception");
}

void exhaustive() {
    std::mt19937 rng(1027);
    for (std::size_t n = 1; n <= 90; ++n) {
        std::vector<std::int32_t> values(n);
        for (auto& value : values) value = static_cast<int>(rng() % 41) - 20;
        Index<> index(values);
        std::vector<Range> ranges;
        for (std::size_t a = 0; a < n; ++a)
            for (std::size_t b = a; b < n; ++b) ranges.push_back({a, b});
        std::shuffle(ranges.begin(), ranges.end(), rng);
        auto answers = index.query_many(ranges);
        for (std::size_t i = 0; i < ranges.size(); ++i) {
            auto r = ranges[i];
            auto expected = *std::min_element(values.begin() + r.first, values.begin() + r.last + 1);
            check(index.minimum(r.first, r.last) == expected && answers[i] == expected, "oracle mismatch");
        }
    }
}

void contracts() {
    Index<> empty(std::vector<std::int32_t>{}, 0);
    check(empty.size() == 0 && empty.payload_bytes() == 0 && empty.query_many({}).empty(), "empty");
    expect_error<std::out_of_range>([&] { (void)empty.minimum(0, 0); });
    using U = std::uint64_t;
    const U top = std::numeric_limits<U>::max();
    std::vector<U> values{top, top-1, top-2, 0};
    // Four 1-wide blocks + three 2-wide blocks + one 4-wide block, and five log bytes.
    const auto bytes = Index<U>::required_payload_bytes(4);
    check(bytes == 8 * sizeof(U) + 5, "storage estimate");
    expect_error<std::length_error>([&] { Index<U> too_small(values, bytes-1); });
    Index<U> index(values, bytes);
    values[1] = 0;
    auto copy = index;
    auto moved = std::move(index);
    check(index.size() == 0 && moved.payload_bytes() == bytes, "move contract");
    check(copy.minimum(0, 1) == top-1 && moved.minimum(0, 3) == 0, "ownership or unsigned range");
    expect_error<std::out_of_range>([&] { (void)moved.minimum(2, 0); });
    expect_error<std::out_of_range>([&] { (void)moved.minimum(1, 4); });
    expect_error<std::out_of_range>([&] { (void)moved.query_many({{0,0},{0,99}}); });
    expect_error<std::length_error>([] {
        (void)Index<U>::required_payload_bytes(std::numeric_limits<std::size_t>::max());
    });
    expect_error<std::length_error>([] {
        (void)Index<U>::required_payload_bytes(std::numeric_limits<std::size_t>::max() / 2);
    });
}

void concurrent_reads() {
    const Index<int> index(std::vector<int>{6, 5, 4, 3, 2, 1});
    std::atomic<bool> correct{true};
    std::vector<std::thread> threads;
    for (int t = 0; t < 4; ++t)
        threads.emplace_back([&] {
            for (int i = 0; i < 5000; ++i)
                if (index.minimum(0, i % 6) != 6 - i % 6) correct.store(false);
        });
    for (auto& thread : threads) thread.join();
    check(correct.load(), "concurrent read");
}

int main() {
    exhaustive();
    contracts();
    concurrent_reads();
    std::cout << "PASS: direct-scan oracle, batch order, limits, snapshot ownership and concurrent reads\n";
}
