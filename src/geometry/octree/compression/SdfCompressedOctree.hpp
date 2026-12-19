#pragma once

#include <glm/glm.hpp>
#include <cstdint>
#include <string>
#include <vector>

#include "src/geometry/octree/compression/SdfCompressionConfig.hpp"
#include "src/geometry/octree/compression/SdfCompressionStats.hpp"
#include "src/geometry/octree/compression/SdfGeometryTemplate.hpp"
#include "src/geometry/octree/compression/SdfSpatialInstance.hpp"

// Compressed document: immutable geometry templates + spatial instances.
// Shared references are explicit template ids; cycles are rejected by
// validate() and deserialization.
class SdfCompressedOctree {
public:
    uint32_t formatVersion = 1;
    uint32_t rootTemplate = 0;
    uint32_t rootInstance = 0;
    std::vector<SdfGeometryTemplate> templates;
    std::vector<SdfSpatialInstance> instances;
    SdfCompressionConfig config;
    SdfCompressionStats stats;

    bool empty() const { return templates.empty() && instances.empty(); }
    uint64_t memoryBytes() const;
    uint64_t payloadBytes() const;
    bool validate(std::string* error = nullptr) const;
    const SdfGeometryTemplate* templateById(uint32_t id) const;
    SdfGeometryTemplate* mutableTemplateById(uint32_t id);
    uint32_t addTemplate(SdfGeometryTemplate tmpl);
    uint32_t addInstance(SdfSpatialInstance instance);
    float evaluate(const glm::vec3& world, int lodLevel = -1) const;
    float evaluateInstance(const SdfSpatialInstance& instance,
                           const glm::vec3& world, int lodLevel = -1) const;
    int32_t findRegionInstance(const glm::vec3& world) const;
    SdfVolume reconstructRegion(uint32_t instanceId, int resolution,
                                int lodLevel = -1) const;
    uint64_t geometryHash() const;
};
