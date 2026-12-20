#pragma once

#include "src/geometry/octree/compression/SdfCompressionConfig.hpp"
#include "src/geometry/octree/compression/SdfGeometryTemplate.hpp"
#include "src/geometry/octree/compression/SdfGpuRuntimeDecision.hpp"

// Chooses between direct compressed GPU evaluation and predecoded dense
// evaluation using the same representation cost table as the optimizer plus
// cache-access pressure. Structural DAG templates always stay direct because
// their child template references encode the hierarchy.
class SdfGpuRuntimeSelector {
public:
    static SdfGpuRuntimeDecision decide(const SdfGeometryTemplate& tmpl,
                                        const SdfCompressionConfig& config);
};
