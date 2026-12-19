#pragma once

#include <string>
#include <vector>

#include "src/geometry/octree/compression/SdfCompressionBenchmarkRow.hpp"

struct SdfCompressionBenchmarkResult {
    std::string description;
    uint64_t sourceNodes = 0;
    uint64_t originalBytes = 0;
    std::vector<SdfCompressionBenchmarkRow> rows;
};
