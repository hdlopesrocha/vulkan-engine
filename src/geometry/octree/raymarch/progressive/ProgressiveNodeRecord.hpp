#pragma once

#include <array>
#include <cstdint>

#include <glm/glm.hpp>

#include "src/core/types/SpaceType.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveDiagnostic.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveStatus.hpp"

// Immutable exact value snapshot of one stored surface octree node record.
// Copies every source payload field needed by the existing raymarch
// representation; no OctreeNode*/ChildBlock*/allocator references are retained.
// The documented +INF SDF-corner missing-data sentinel (RM_INF) is preserved;
// NaN and -INF are rejected as invalid record data.
struct ProgressiveNodeRecord {
    glm::vec3 cubeMin{0.0f};
    float cubeSize = 0.0f;
    std::array<float, 8> sdf{};
    std::int32_t brushIndex = 0;
    std::int32_t textureType = 0;
    glm::vec3 hsv{0.0f};
    glm::vec2 uvData{0.0f};
    std::uint8_t lod = 0u;
    std::uint8_t chunkLod = 0u;
    float inverseLipschitz = 0.0f;
    std::int32_t resolvedMaterialIndex = -1;
    bool payloadDerived = false;
    bool sourceChunk = false;
    bool sourceLeaf = false;
    SpaceType sourceType = SpaceType::Surface;

    ProgressiveStatus validate(ProgressiveDiagnostic* diagnostic = nullptr) const;
    bool operator==(const ProgressiveNodeRecord&) const = default;
    bool operator!=(const ProgressiveNodeRecord&) const = default;
};
