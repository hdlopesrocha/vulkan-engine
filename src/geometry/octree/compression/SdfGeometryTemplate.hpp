#pragma once

#include <glm/glm.hpp>
#include <cstdint>
#include <vector>

#include "src/geometry/octree/compression/SdfErrorBounds.hpp"
#include "src/geometry/octree/compression/SdfAdaptiveQuantizedModel.hpp"
#include "src/geometry/octree/compression/SdfBlockFloatingPointModel.hpp"
#include "src/geometry/octree/compression/SdfFourierModel.hpp"
#include "src/geometry/octree/compression/SdfLorenzoModel.hpp"
#include "src/geometry/octree/compression/SdfGeometryDescriptor.hpp"
#include "src/geometry/octree/compression/SdfLowRankModel.hpp"
#include "src/geometry/octree/compression/SdfProgressiveModel.hpp"
#include "src/geometry/octree/compression/SdfRepresentationKind.hpp"
#include "src/geometry/octree/compression/SdfSourceTree.hpp"
#include "src/geometry/octree/compression/SdfStructuralNode.hpp"
#include "src/geometry/octree/compression/SdfTemplateLod.hpp"
#include "src/geometry/octree/compression/SdfVolume.hpp"
#include "src/geometry/octree/compression/SdfWaveletModel.hpp"

// Reusable, placement-independent geometry template. All coordinates are in
// the normalized local cube localMin..localMax; material/appearance and world
// placement belong to SdfSpatialInstance.
class SdfGeometryTemplate {
public:
    uint32_t id = 0;
    uint32_t version = 1;
    SdfRepresentationKind kind = SdfRepresentationKind::Original;
    glm::vec3 localMin{0.0f, 0.0f, 0.0f};
    glm::vec3 localMax{1.0f, 1.0f, 1.0f};

    SdfStructuralNode structural;
    SdfSourceTree originalSource;
    SdfVolume canonicalVolume;
    SdfFourierModel fourier;
    SdfWaveletModel wavelet;
    SdfLowRankModel lowRank;
    SdfProgressiveModel progressive;
    SdfLorenzoModel lorenzo;
    SdfBlockFloatingPointModel blockFloat;
    SdfAdaptiveQuantizedModel adaptiveQuant;

    std::vector<SdfTemplateLod> lods;
    SdfErrorBounds errorBounds;
    SdfGeometryDescriptor descriptor;
    uint64_t structuralHash = 0;
    uint64_t geometrySignature = 0;
    uint32_t methodId = 0;
    float gpuEvalCost = 1.0f;
    uint64_t encodedBytes = 0;

    bool valid() const;
    uint64_t memoryBytes() const;
    uint64_t payloadBytes() const;
    float evaluateLocal(const glm::vec3& local, int lodLevel = -1) const;
    SdfVolume reconstructVolume(int resolution, int lodLevel = -1) const;
};
