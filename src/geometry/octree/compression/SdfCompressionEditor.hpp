#pragma once

#include <cstdint>
#include <string>

#include "src/geometry/octree/compression/SdfCompressedOctree.hpp"
#include "src/geometry/octree/compression/SdfCompressionConfig.hpp"
#include "src/geometry/octree/compression/SdfSourceTree.hpp"

// Copy-on-Write template editing and incremental dirty-region recompression.
// Unaffected instances and templates are retained with stable ids.
class SdfCompressionEditor {
public:
    static uint32_t referenceCount(const SdfCompressedOctree& document,
                                   uint32_t templateId);
    static uint32_t detachInstanceTemplate(SdfCompressedOctree& document,
                                           uint32_t instanceId);
    static bool updateInstanceTemplate(SdfCompressedOctree& document,
                                       uint32_t instanceId,
                                       const SdfGeometryTemplate& updated);
    static uint32_t recompressRegion(SdfCompressedOctree& document,
                                     const SdfSourceTree& source,
                                     int32_t nodeIndex,
                                     const SdfCompressionConfig& config);
    static void compactTemplates(SdfCompressedOctree& document);
};
