# CacheRMQ

CacheRMQ is a dependency-free C++17 range-minimum index. Build one snapshot of an integer array and ask for the smallest value between any two indices in O(1) time. It fits dashboards, offline analytics and reporting jobs that query a fixed dataset many times.

For example, a monitoring service has one available-memory reading per minute. Different reports ask for the lowest reading during different incident windows. Build one index over the completed readings and share it among report workers. Each request performs a bounds check and two table lookups. Map timestamps to sample indices in the calling application.

## Start here

Copy the **include/cache_rmq** directory into your project's include path. The library is header-only. No linking step, runtime dependency or Python installation is required. From the extracted CacheRMQ folder, try the included application.

**Windows PowerShell, with MinGW-w64 g++**

```powershell
g++ -std=c++17 -O2 -Iinclude examples/telemetry.cpp -o telemetry.exe
.\telemetry.exe
g++ -std=c++17 -O2 -Iinclude tools/query.cpp -o cache-rmq.exe
.\cache-rmq.exe examples/values.txt examples/ranges.txt
```

**Linux, with GNU Make and a C++17 compiler**

```sh
make example
make
./build/cache-rmq examples/values.txt examples/ranges.txt
```

Both examples print three answers, one per line: **841, 702, 830**. To install the header and CLI under a user-writable prefix:

```sh
make install PREFIX="$HOME/.local"
c++ -std=c++17 -O2 -I"$HOME/.local/include" examples/telemetry.cpp -o telemetry
```

## Use the API

```cpp
#include <cache_rmq/index.hpp>
#include <cstdint>
#include <vector>

int main() {
    using Index = cache_rmq::Index<std::int64_t>;
    std::vector<std::int64_t> readings{890, 841, 856, 702, 719, 830};

    const Index index(readings, 64ULL * 1024 * 1024); // Optional payload limit in bytes.
    auto lowest = index.minimum(2, 5);                // 702, inclusive endpoints.
    auto batch = index.query_many({{5, 5}, {0, 2}});  // {830, 841}, in request order.
    return lowest == 702 && batch[0] == 830 ? 0 : 1;
}
```

| Operation | Contract |
|---|---|
| Index(values[, max_payload_bytes]) | Builds an owning snapshot of the input. Changing or destroying the input later is safe. Accepts standard integral value types other than bool. Defaults to int32_t. |
| minimum(first, last) | Zero-based inclusive indices. A single-element interval is valid. Invalid or reversed bounds throw std::out_of_range. Performs no query-time allocation. |
| query_many(ranges) | Returns one value per interval, in input order. An invalid interval throws and the caller receives no partial result. An empty batch returns an empty vector. |
| size(), payload_bytes() | Return the element count and logical table/log storage in bytes. |
| Index::required_payload_bytes(n) | Computes the logical storage needed before construction. A size-calculation overflow or a build over the configured budget throws std::length_error. Allocation failure can throw std::bad_alloc. |

An empty snapshot accepts an empty batch. Every individual query on an empty snapshot throws. Copies share immutable storage and cost O(1). A moved-from index is empty. Multiple threads can call const operations concurrently after safe publication. Coordinate replacement or destruction of a handle with any readers of that same handle.

## Capacity and updates

The index stores a minimum for every valid block of lengths 1, 2, 4 and so on. All blocks of one length are packed together. A query of length m uses the largest power of two at most m. One block starts at the left endpoint and one ends at the right endpoint. Their overlap is harmless for a minimum.

Construction takes O(n log n) time and space. A batch of q queries takes O(q) time and needs O(q) space for its result. Only the result vector is created for a batch.

| Number of readings | 32-bit values | 64-bit values |
|---:|---:|---:|
| 100,000 | 6.08 MiB | 12.07 MiB |
| 1,000,000 | 73.25 MiB | 145.54 MiB |

These are logical payload sizes. Allow extra memory for the original array during construction, allocator metadata, fixed row offsets, any batch output, and old snapshots still held by readers. To refresh a dataset, build the replacement first, then publish it under the application's synchronization. Both snapshots may coexist. For frequent point updates, a segment tree supports updates and queries in O(log n). For just one or two queries, a direct scan avoids the build cost.

## Query real files

```text
cache-rmq VALUES_FILE QUERIES_FILE|- [MAX_INDEX_MIB]
```

- Values file: one signed 64-bit decimal integer per nonblank line, in sample order.
- Queries file: two space-separated, nonnegative decimal indices per nonblank line. A dash in place of the query filename reads standard input. Blank lines are skipped. No header is required. Records can contain up to 256 bytes before the line terminator.
- Standard output receives one decimal answer per line in query order. Queries stream one row at a time. If a later row fails, earlier answers can already have been written. Check exit status before treating output as complete.
- The CLI defaults to a 256 MiB logical index budget. The optional third argument changes it. File, data and resource errors report to standard error and return status 1. An incorrect argument count returns 2. Success returns 0.

## Reproduce the performance experiment

```sh
make benchmark
./build/bench 262144 200000 fixed 9
./build/bench 262144 200000 mixed 9
```

The benchmark accepts array size, query count, workload (slide, fixed, mixed) and trial count. It compares the checked public index with three research implementations. All get identical inputs, a warm-up, rotating execution order and exact answer validation. The timer covers the query batch. Index construction, text parsing, I/O and validation are outside it.

Median **ns/query** for 262,144 signed 32-bit readings, 200,000 queries and nine trials on a virtualized AMD EPYC 7763 with GCC 14.2.0 and -O2:

| Workload | Index-major baseline | Level-major baseline | Grouped queries | Public index |
|---|---:|---:|---:|---:|
| Sliding window | 4.36 | 2.19 | 4.00 | 1.99 |
| Fixed width, random starts | 19.41 | 5.22 | 6.11 | 4.58 |
| Mixed widths, random starts | 25.48 | 22.63 | 22.95 | 19.26 |

Compare the first two columns to isolate the layout effect. The public index also packs valid blocks and uses one-byte log entries, so its entire gain cannot be attributed to layout alone. The benchmark measures elapsed time; it collects no hardware cache-miss counters. Build costs and query distribution matter when deciding whether this helps your application.

[Current benchmark CSV](results/public-index.csv) · [Original layout experiment and algorithm walkthrough](docs/layout-experiment.md)

## Verify a build

On Linux, run `make test` with Python 3 available for the CLI integration tests. On Windows with MinGW-w64 and Python 3:

```powershell
g++ -std=c++17 -O2 -Iinclude -pthread tests/index_test.cpp -o index-test.exe
.\index-test.exe
g++ -std=c++17 -O2 -Iinclude tools/query.cpp -o cache-rmq.exe
python tests/cli_test.py .\cache-rmq.exe
```

The release was exercised on x86-64 Linux with GCC 14.2.0. Tests compare every interval of arrays of sizes 1–90 with a direct scan and cover shuffled batches, empty inputs, reversed/out-of-bounds indices, integer extremes, allocation budgets, overflow, snapshot ownership, concurrent readers, and malformed CLI files. AddressSanitizer and UndefinedBehaviorSanitizer checks passed with leak detection disabled in the test environment. Windows and Arm hardware were not exercised for this release.

The public integration surface is **include/cache_rmq/index.hpp**. The root main.cpp and rmq.hpp are the benchmark entry point and its experimental implementations.
