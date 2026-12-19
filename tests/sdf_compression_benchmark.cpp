// Repeatable CPU benchmark for the adaptive SDF compression subsystem.
// Run scripts/bench_sdf_compression.sh; output is measured, never invented.
#include <iostream>
#include "src/geometry/octree/compression/SdfCompressionBenchmark.hpp"

int main() {
    const SdfCompressionBenchmarkResult result =
        SdfCompressionBenchmark::runSynthetic(2);
    std::cout << SdfCompressionBenchmark::formatTable(result);
    return result.rows.size() == 6 ? 0 : 1;
}
