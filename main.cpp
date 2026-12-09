#include "rmq.hpp"
#include "include/cache_rmq/index.hpp"

#include <array>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numeric>
#include <random>
#include <string>

using namespace rmq;
using Clock = std::chrono::steady_clock;

std::vector<Query> make_queries(int n, int count, const std::string& pattern,
                                std::mt19937& rng) {
    std::vector<Query> queries;
    queries.reserve(count);
    const auto logs = floor_logs(n);
    for (int i = 0; i < count; ++i) {
        int length;
        if (pattern == "slide") {
            length = std::min(n, 61);
            int left = i % (n - length + 1);
            queries.push_back({left, left + length - 1});
            continue;
        }
        if (pattern == "mixed") {
            const int k = std::uniform_int_distribution<int>(0, logs[n])(rng);
            length = std::uniform_int_distribution<int>(1 << k,
                              std::min(n, (2 << k) - 1))(rng);
        } else {
            length = std::min(n, 61);
        }
        const int left = std::uniform_int_distribution<int>(0, n - length)(rng);
        queries.push_back({left, left + length - 1});
    }
    return queries;
}

Value scan(const std::vector<Value>& values, Query q) {
    return *std::min_element(values.begin() + q.left, values.begin() + q.right + 1);
}

void self_test() {
    std::mt19937 rng(97);
    for (int n = 1; n <= 70; ++n) {
        std::vector<Value> values(n);
        for (auto& v : values) v = static_cast<int>(rng() % 13) - 6;
        auto logs = floor_logs(n);
        SparseTable<false> by_index(values, logs[n] + 1);
        SparseTable<true> by_level(values, logs[n] + 1);
        std::vector<Query> queries;
        for (int l = 0; l < n; ++l)
            for (int r = l; r < n; ++r) queries.push_back({l, r});
        std::shuffle(queries.begin(), queries.end(), rng);
        std::vector<Value> expected, actual(queries.size());
        for (Query q : queries) expected.push_back(scan(values, q));
        auto check = [&] {
            if (actual != expected) throw std::runtime_error("Self-test failed");
            std::fill(actual.begin(), actual.end(), 1000);
        };
        in_order(by_index, logs, queries, actual);
        check();
        in_order(by_level, logs, queries, actual);
        check();
        grouped(by_level, logs, queries, actual);
        check();
    }
    std::cout << "PASS: every interval for sizes 1..70, all three methods.\n";
}

int parse_positive(const char* raw, int limit) {
    const std::string arg(raw);
    std::size_t used = 0;
    long value = std::stol(arg, &used);
    if (used != arg.size() || value < 1 || value > limit)
        throw std::invalid_argument("Numeric argument outside supported range");
    return static_cast<int>(value);
}

void benchmark(int n, int count, const std::string& pattern, int repeats) {
    std::mt19937 rng(42);
    std::vector<Value> values(n);
    for (auto& v : values) v = std::uniform_int_distribution<int>(-1000000, 1000000)(rng);
    auto queries = make_queries(n, count, pattern, rng);
    auto logs = floor_logs(n);
    SparseTable<false> by_index(values, logs.back() + 1);
    SparseTable<true> by_level(values, logs.back() + 1);
    const cache_rmq::Index<Value> packed(values);
    std::vector<Value> expected(count), actual(count);
    in_order(by_level, logs, queries, expected);
    for (int i = 0; i < std::min(64, count); ++i) {
        const int id = static_cast<int>(static_cast<long long>(i) * count / std::min(64, count));
        if (scan(values, queries[id]) != expected[id])
            throw std::runtime_error("Brute-force check failed");
    }

    const std::array<std::string, 4> names{"index_order", "level_order", "level_grouped", "public_index"};
    std::array<std::vector<double>, 4> samples;
    // One warm-up per method, followed by a rotating order to vary who runs first.
    for (int trial = -1; trial < repeats; ++trial) {
        for (int slot = 0; slot < 4; ++slot) {
            int method = (slot + trial + 4) % 4;
            std::fill(actual.begin(), actual.end(), std::numeric_limits<Value>::max());
            auto start = Clock::now();
            if (method == 0) in_order(by_index, logs, queries, actual);
            if (method == 1) in_order(by_level, logs, queries, actual);
            if (method == 2) grouped(by_level, logs, queries, actual);
            if (method == 3) {
                for (std::size_t i = 0; i < queries.size(); ++i)
                    actual[i] = packed.minimum(queries[i].left, queries[i].right);
            }
            auto stop = Clock::now();
            if (actual != expected) throw std::runtime_error("Answer mismatch");
            if (trial >= 0)
                samples[method].push_back(std::chrono::duration<double, std::nano>(stop - start).count() / count);
        }
    }
    std::cout << "n,queries,pattern,method,repeats,min_ns_per_query,median_ns_per_query,max_ns_per_query\n";
    for (int method = 0; method < 4; ++method) {
        auto& times = samples[method];
        std::sort(times.begin(), times.end());
        const auto m = times.size() / 2;
        double median = (times[(times.size()-1)/2] + times[m]) / 2.0;
        std::cout << n << ',' << count << ',' << pattern << ',' << names[method] << ','
                  << repeats << ',' << std::fixed << std::setprecision(2) << times.front()
                  << ',' << median << ',' << times.back() << '\n';
    }
}

int main(int argc, char** argv) {
    try {
        if (argc == 2 && std::string(argv[1]) == "--test") {
            self_test();
            return 0;
        }
        if (argc != 1 && argc != 5)
            throw std::invalid_argument("Usage: rmq N queries mixed|slide|fixed repeats, or rmq --test");
        int n = argc == 1 ? 65536 : parse_positive(argv[1], 1048576);
        int count = argc == 1 ? 200000 : parse_positive(argv[2], 2000000);
        std::string pattern = argc == 1 ? "mixed" : argv[3];
        int repeats = argc == 1 ? 9 : parse_positive(argv[4], 100);
        if (pattern != "mixed" && pattern != "slide" && pattern != "fixed")
            throw std::invalid_argument("Unknown query pattern");
        benchmark(n, count, pattern, repeats);
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
