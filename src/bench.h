#pragma once
#include <cstdint>

// Fixed-depth search over a set of positions. The total node count is a "signature":
// it changes only when search or eval behaviour changes. Returns total nodes.
uint64_t run_bench(int depth);  // depth 0 = default
