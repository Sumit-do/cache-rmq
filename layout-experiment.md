# CacheRMQ layout experiment

This document records the original three-method experiment. Run commands from the project root. The current benchmark also includes the public library implementation. For application integration and current measurements, see the [project README](../README.md).

Can two constant-time answers to the same competitive-programming problem take noticeably different time on a CPU? This small C++17 experiment changes the **layout of a sparse table**, then tests a second idea: **reorder an offline batch of queries** to reuse one level at a time.

## Run it

You need a C++17 compiler. From the extracted folder, in Windows PowerShell with MinGW-w64 g++ installed:

```powershell
g++ -std=c++17 -O2 main.cpp -o rmq.exe
.\rmq.exe --test
.\rmq.exe 262144 200000 fixed 9
.\rmq.exe 262144 200000 mixed 9
```

On Linux or macOS:

```sh
c++ -std=c++17 -O2 main.cpp -o rmq
./rmq --test
./rmq 262144 200000 fixed 9
```

Arguments are array size, number of queries, pattern, and timed trials per method. Running without arguments uses 65,536 elements, 200,000 mixed queries and nine trials. Output is CSV. Times are nanoseconds per query averaged across each batch, then summarized across trials. Read the median first. Benchmarks use one thread.

## The DSA part

Given a fixed array and many inclusive ranges [L, R], return the minimum of each range. Let T(k, i) store the minimum of the block of length 2^k starting at i. A block at level k combines two adjacent blocks from level k−1. Preprocessing takes O(n log n) time and space.

For a query of length m, choose k = floor(log2(m)). Compare the blocks of length 2^k starting at L and ending at R. They cover the whole query, and repeating an element cannot change the minimum. A precomputed log lookup makes each query O(1).

Try it by hand: for [8, 6, 2, 9, 4, 7] and query [1, 5], the length is 5 and k is 2. The blocks cover indices [1, 4] and [2, 5]. Both minima are 2. This overlap trick would double-count elements if you used it for sums.

## The CPU experiment

| Method | What changes |
|---|---|
| index_order | Flatten T as i × levels + k. All levels for one start position sit together. Answer queries in arrival order. |
| level_order | Flatten T as k × n + i. All starting positions for one level sit together. Use the same query order and algorithm. |
| level_grouped | Use the level-major table. Count queries by k, group their IDs with prefix sums, and write each answer back at its original ID. Group allocation, both passes and output writes are timed. |

For n = 262,144 there are 19 levels. At a fixed level, advancing the start by one moves **76 bytes** in index-major storage versus **4 bytes** in level-major storage. On a 64-byte cache line, sixteen adjacent 4-byte entries fit together if aligned. This gives a concrete prediction: packed storage should help when a workload repeatedly uses the same level. Random starting positions can also benefit because that level occupies a smaller span of memory.

Grouping is a separate hypothesis. The grouping work costs O(q + log n) time and additional space for q queries. It can concentrate table reads, but it also introduces extra passes and indirect reads and writes. It requires all queries upfront. Compare the first two rows to isolate layout, then the last two to isolate grouping.

## Workloads and checks

- **slide** moves a length-61 window one element at a time, wrapping at the end. Length is capped at n.
- **fixed** uses the same window length and selects starting indices randomly. Comparing fixed and slide helps separate reuse of one level from sequential access.
- **mixed** samples a level uniformly, then a valid length in that level and a random start. This deliberately exercises all levels. It is a synthetic workload.
- Every method uses the same array and queries. The data generator is seeded with 42. Build time, query generation and validation are outside the timer. Each method gets a warm-up and the order rotates between timed trials. These are warmed batch-throughput measurements.
- The self-test checks every interval for sizes 1 through 70 against a direct scan, with shuffled query order, negative values and duplicates. Each benchmark also checks up to 64 intervals by direct scan and compares every output from every run to the baseline.

## Example result

Environment: virtualized x86-64 Linux reporting AMD EPYC 7763, GCC 14.2.0, -O2. Each row below used n = 262,144, q = 200,000 and nine timed trials. The raw min/median/max at three array sizes are in results/example.csv.

| Workload | Index-major | Level-major | Level-major with grouping |
|---|---:|---:|---:|
| Sliding | 4.64 | 2.66 | 4.52 |
| Fixed length, random starts | 26.39 | 6.45 | 7.82 |
| Mixed lengths, random starts | 24.69 | 23.49 | 22.45 |

All cells are median ns/query. On the fixed-length workload, the layout change delivered about **4.1× the throughput**. Grouping added overhead on the same workload because all queries already shared a level. The small difference between 23.49 and 22.45 on mixed lengths had overlapping trial ranges; this run gives little reason to choose grouping there.

The benchmark measures elapsed time. The stride calculation offers a locality explanation; no hardware cache misses were counted. Compiler, CPU, frequency changes and other activity can affect timings. Repeat on your own machine before quoting a speedup. To explore the effect of working-set size, hold the pattern and query count fixed and repeat at n = 1024, 65536 and 262144.

## Reading order

1. In rmq.hpp, trace the two index formulas and one call to answer.
2. Trace grouped with query levels [2, 0, 2, 1]. The visitation order of IDs is [1, 3, 0, 2], but outputs retain their original positions.
3. In main.cpp, check exactly where the timer starts and stops. Predict which approach wins on fixed-length queries, then run it.
